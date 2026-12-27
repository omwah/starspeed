// The four conversations of The Long Ebb: the layout and the files they are drawn from, the four
// graphs read by the engine's own reader and walked from their starts to every end, the actions
// that take parts and fuel out of the tug, and the talks run in the game: opened by a new game,
// handing over to the trade page, and saved in the middle.
#include "content/content.h"
#include "core/error.h"
#include "core/sha256.h"
#include "formats/modern/png.h"
#include "games/common/campaign/campaign.h"
#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/combat/ship_model.h"
#include "games/common/dialog/dialog.h"
#include "games/common/hooks/game_data.h"
#include "games/common/hooks/talk_actions.h"
#include "games/common/replay.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/common/trade/trade_components.h"
#include "games/common/world/components.h"
#include "games/long_ebb/long_ebb_talk.h"
#include "games/long_ebb/tests/long_ebb_run.h"
#include "games/wide/supply/dialogue_json.h"
#include "games/wide/supply/flipbook_scene.h"
#include "games/wide/supply/sprite_json.h"
#include "games/wide/supply/talk_layout_json.h"
#include "wide/formats/png_read.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <gtest/gtest.h>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace starspeed;
using namespace long_ebb_tests;
using nlohmann::json;
using vars_map = std::map<std::string, std::int64_t>;

/// A file of the game, as text.
std::string text_of(const std::string& path) {
    std::ifstream in(game_dir + "/" + path, std::ios::binary);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

json json_of(const std::string& path) {
    return json::parse(text_of(path));
}

/// A picture of the game's folder `folder` (its file `file`), decoded.
core::result<content::image> picture_of(const std::string& folder, const std::string& file) {
    const auto bytes = text_of(folder + file);
    return formats::decode_png({reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()});
}

/// The speaker `scenes/2d/<name>.json` with its sprite, read by the engine's own readers.
core::result<games::animation::sprite_speaker> read_speaker(const std::string& name) {
    const auto sheet = [](const std::string& file) { return picture_of("sprites/", file); };
    const auto sprite = [&](const std::string& called)
        -> core::result<std::shared_ptr<const games::animation::sprite_sheet>> {
        const std::string file = "sprites/" + called + ".json";
        auto read = games::supply::read_sprite(text_of(file), file, sheet, {});
        if (!read)
            return std::unexpected(read.error());
        return std::make_shared<const games::animation::sprite_sheet>(std::move(*read));
    };
    const std::string file = "scenes/2d/" + name + ".json";
    return games::supply::read_sprite_speaker(text_of(file), file, sprite);
}

/// The four speakers: their number and name.
struct speaker {
    int number;
    const char* name;
};
constexpr std::array<speaker, 4> speakers{
    {{2, "vellid"}, {3, "orrow"}, {4, "sesh"}, {5, "warden"}}};

/// One conversation as the game reads it: its graph by the engine's own reader, and its words.
struct talk_files {
    games::dialog::conversation graph;
    formats::dialog_bin words;
};

talk_files read_talk(const char* name) {
    talk_files out;
    auto graph =
        games::dialog::parse_conversation(json_of(std::string("dialog/") + name + ".json"));
    EXPECT_TRUE(graph) << name << ": " << (graph ? "" : graph.error().message);
    if (graph)
        out.graph = std::move(*graph);
    formats::dialog_limits limits;
    limits.left = 5;
    limits.right = 2;
    auto words = games::supply::read_dialogue_json(text_of(std::string("words/") + name + ".json"),
                                                   std::string("words/") + name + ".json", limits);
    EXPECT_TRUE(words) << name << ": " << (words ? "" : words.error().message);
    if (words)
        out.words = std::move(*words);
    return out;
}

/// How many options a state offers now: its lines that hold, then its buttons.
std::size_t option_count(const games::dialog::conversation_runner& runner) {
    const auto* state = runner.current();
    if (!state)
        return 0;
    if (!state->continue_to.empty())
        return 1;
    return runner.lines().size() + state->choices.size();
}

/// What the game's own actions do to the variables a graph reads: the stand-in the walks run on.
void apply_action(vars_map& vars, const std::string& action) {
    const auto colon = action.find(':');
    if (action.substr(0, colon) != "ebb" || colon == std::string::npos)
        return;
    std::vector<std::string> parts;
    std::stringstream in(action.substr(colon + 1));
    for (std::string part; std::getline(in, part, ':');)
        parts.push_back(part);
    if (parts[0] == "give" || parts[0] == "gift") {
        auto& have = vars["have." + parts[1]];
        const auto change =
            (parts[0] == "give" ? -1 : 1) * static_cast<std::int64_t>(std::stoi(parts[2]));
        have = std::max<std::int64_t>(0, have + change);
        // (What is given may be a working fitted part, which the stand-in takes to be so.)
        auto& working = vars["have.working." + parts[1]];
        working = std::clamp<std::int64_t>(working + (change < 0 ? change : 0), 0, have);
    } else if (parts[0] == "toll_part") {
        vars["have.spares"] = std::max<std::int64_t>(0, vars["have.spares"] - 1);
    } else if (parts[0] == "treaty") {
        vars["species." + parts[1] + ".treaty"] = std::stoi(parts[2]);
    } else if (parts[0] == "attack") {
        vars["hostile"] = 2;
    } else if (parts[0] == "peace") {
        vars["hostile"] = 0;
    }
}

/// The starting situations a graph is walked from: each place the talk can be, poor and rich, and
/// each variable a condition of the graph reads set to each value it is compared with.
std::vector<vars_map> starts_of(const games::dialog::conversation& graph) {
    std::set<std::pair<std::string, std::int64_t>> asked;
    const auto note = [&](const std::vector<games::dialog::condition>& when) {
        for (const auto& c : when)
            if (c.other.empty()) {
                asked.insert({c.variable, c.value});
                asked.insert({c.variable, c.value + 1});
            }
    };
    for (const auto& rule : graph.start)
        note(rule.when);
    for (const auto& rule : graph.on_end)
        note(rule.when);
    for (const auto& [id, state] : graph.states) {
        for (const auto& branch : state.branches)
            note(branch.when);
        for (const auto& line : state.list)
            note(line.when);
    }
    std::vector<vars_map> bases;
    for (const int place : {0, 1, 2, 3, 4, 5, 6, 7})
        for (const int rich : {0, 3}) {
            vars_map v{{"ebb.place", place},
                       {"have.spares", rich},
                       {"species.2.standing", 4},
                       {"species.3.standing", 16},
                       {"species.4.standing", 10}};
            for (const char* item : {"ballast_ice", "tide_chart", "keel_weld", "wake_line",
                                     "seed_case", "plating", "star_compass"}) {
                v[std::string("have.") + item] = rich;
                v[std::string("have.working.") + item] = rich;
            }
            bases.push_back(v);
        }
    std::vector<vars_map> out = bases;
    // (And each base with the flags the graph asks about set at random, the treaties too: a fixed
    // run of numbers, so the walk is the same each time.)
    std::uint32_t seed = 12345;
    for (const auto& base : bases)
        for (int round = 0; round < 12; ++round) {
            auto v = base;
            for (const auto& [name, value] : asked) {
                // (The calls' flags have their own situations below.)
                if (name.starts_with("mod.long-ebb."))
                    continue;
                seed = seed * 1664525u + 1013904223u;
                if (!name.starts_with("have.") && name != "ebb.place" &&
                    !name.ends_with(".standing"))
                    v[name] = (seed >> 16) & 1;
            }
            out.push_back(std::move(v));
        }
    // (One loan aboard, and two: the bases hold all of them or none.)
    for (const std::vector<const char*>& held :
         {std::vector<const char*>{"tide_chart"}, {"keel_weld", "wake_line"}}) {
        auto v = bases.front();
        for (const char* loan : held)
            v[std::string("have.") + loan] = 1;
        v["species.5.met"] = 1;
        out.push_back(std::move(v));
    }
    // (The Warden's calls: each with the Warden met and as many loans aboard as it tells of.)
    for (int hail = 1; hail <= 3; ++hail) {
        auto v = bases.front();
        v["species.5.met"] = 1;
        v["mod.long-ebb.hail"] = hail;
        int held = 0;
        for (const char* loan : {"tide_chart", "keel_weld", "wake_line"})
            if (held++ < hail)
                v[std::string("have.") + loan] = 1;
        out.push_back(std::move(v));
    }
    {
        // (And the Warden hung up on.)
        auto v = bases.front();
        v["species.5.met"] = 1;
        v["mod.long-ebb.cut_warden"] = 1;
        out.push_back(std::move(v));
    }
    for (const auto& base : {bases.front(), bases[1], bases[3], bases.back()})
        for (const auto& [name, value] : asked) {
            if (name.starts_with("have.") || name == "ebb.place")
                continue;
            auto v = base;
            v[name] = value;
            out.push_back(std::move(v));
        }
    // (A case of copies aboard is handed in by a later talk, which asks for two things at once:
    // the name given, or the day.)
    if (asked.contains({"ebb.case_copies", 1}))
        for (const auto& [name, value] : {std::pair<const char*, int>{"ebb.vellid_name", 1},
                                          std::pair<const char*, int>{"ebb.day", 31}}) {
            auto v = bases[6]; // (at Lectern)
            v["ebb.case_copies"] = 1;
            v[name] = value;
            if (std::string_view(name) == "ebb.day")
                v["ebb.place"] = 0;
            out.push_back(std::move(v));
        }
    return out;
}

/// What a search of a graph found.
struct exploration {
    std::set<std::string> stopped_at; ///< the states that were waiting for a choice
    std::set<std::string> dead_ends;  ///< states that offered nothing
    std::size_t ends = 0;             ///< talks that finished
    bool bounded = false;             ///< the search stopped at its limit
};

/// Walks `graph` by every path of choices from every start, with each action doing what the game's
/// code does to the variables.
exploration explore(const games::dialog::conversation& graph, const std::vector<vars_map>& starts) {
    exploration found;
    constexpr std::size_t limit = 40000;
    struct node {
        std::size_t start;
        std::vector<std::size_t> path;
    };
    std::vector<node> queue;
    std::set<std::pair<std::size_t, std::string>> seen;
    // Replays a path and says where it ends (with the values), and how many options it offers.
    const auto replay = [&](const node& n, std::size_t& options) -> std::optional<std::string> {
        vars_map vars = starts[n.start];
        games::dialog::conversation_runner runner(
            graph, vars, [&](const std::string& action, vars_map& v) { apply_action(v, action); });
        for (const auto at : n.path)
            if (runner.finished() || !runner.choose(at))
                return std::nullopt;
        options = option_count(runner);
        if (runner.finished())
            return "$finished";
        found.stopped_at.insert(runner.current()->id);
        std::string text = runner.current()->id + "|";
        for (auto& [k, v] : vars)
            text +=
                k + "=" +
                std::to_string(k.ends_with(".standing") ? std::clamp<std::int64_t>(v, 0, 24) : v) +
                ",";
        return text;
    };
    const auto visit = [&](node n) {
        std::size_t options = 0;
        const auto where = replay(n, options);
        if (!where || !seen.insert({n.start, *where}).second)
            return;
        if (*where == "$finished") {
            ++found.ends;
            return;
        }
        if (options == 0)
            found.dead_ends.insert(where->substr(0, where->find('|')));
        if (queue.size() >= limit) {
            found.bounded = true;
            return;
        }
        queue.push_back(std::move(n));
    };
    for (std::size_t s = 0; s < starts.size(); ++s)
        visit({s, {}});
    for (std::size_t head = 0; head < queue.size(); ++head) {
        const node here = queue[head];
        std::size_t options = 0;
        (void)replay(here, options);
        for (std::size_t option = 0; option < options; ++option) {
            node next = here;
            next.path.push_back(option);
            visit(std::move(next));
        }
    }
    return found;
}

} // namespace

// ---------------------------------------------------------------- the layout and the files

TEST(long_ebb_talk, the_layout_is_read_by_the_engine_and_written_back_the_same) {
    const auto layout =
        games::supply::talk_layout_from_json(json_of("layouts/talk.json"), "layouts/talk.json");
    ASSERT_TRUE(layout) << layout.error().message;
    EXPECT_EQ(layout->buttons_picture, "talk_buttons");
    EXPECT_TRUE(layout->right_button_cut && layout->right_button_lit_cut);
    const auto again =
        games::supply::talk_layout_from_json(games::supply::talk_layout_to_json(*layout), "again");
    ASSERT_TRUE(again) << again.error().message;
    EXPECT_EQ(games::supply::talk_layout_to_json(*again),
              games::supply::talk_layout_to_json(*layout));
}

TEST(long_ebb_talk, the_conversations_scenes_and_terrains_agree_with_each_other) {
    const auto index = json_of("dialog/conversations.json");
    ASSERT_EQ(index.size(), 4u);
    std::set<int> numbers;
    for (const auto& entry : index) {
        const int species = entry.at("species");
        const std::string name = entry.at("graph");
        const auto it =
            std::ranges::find_if(speakers, [&](const speaker& s) { return s.number == species; });
        ASSERT_NE(it, speakers.end());
        EXPECT_EQ(name, it->name);
        EXPECT_EQ(entry.at("bin"), "words/" + name + ".json");
        const auto speaker_scene = json_of("scenes/2d/" + std::string(entry.at("pan")) + ".json");
        EXPECT_EQ(speaker_scene.at("kind"), "sprite");
        EXPECT_EQ(speaker_scene.at("sprite"), name);
        EXPECT_EQ(speaker_scene.at("species"), species);
        EXPECT_EQ(speaker_scene.at("terrain"), entry.at("terrain")) << name;
        const auto terrain = json_of("scenes/2d/" + std::string(entry.at("terrain")) + ".json");
        EXPECT_EQ(terrain.at("kind"), "terrain");
        EXPECT_TRUE(numbers.insert(entry.at("terrain_number").get<int>()).second)
            << "each terrain has a number of its own";
    }
}

// The three peoples met on a journey each have a second terrain, their own ship from inside,
// staged for a hail in open space. It must serve the speaker as the hall does: the engine reads
// it, it is the hall's size with the hall's place and turned colours, and the speaker's frames lie
// on it.
TEST(long_ebb_talk, each_people_met_on_a_journey_has_its_ship_from_inside_as_a_second_terrain) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto load = [](const std::string& file) -> core::result<content::image> {
        const auto bytes = text_of("scenes/2d/" + file);
        return formats::decode_png(
            {reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()});
    };
    for (const std::string people : {"vellid", "orrow", "sesh"}) {
        const auto scene = json_of("scenes/2d/" + people + ".json");
        const std::string hall_file = "scenes/2d/" + std::string(scene.at("terrain")) + ".json";
        const std::string ship_file = "scenes/2d/" + people + "_ship.json";
        const auto hall = games::supply::read_terrain_scene(text_of(hall_file), hall_file, load);
        ASSERT_TRUE(hall) << hall.error().message;
        const auto ship = games::supply::read_terrain_scene(text_of(ship_file), ship_file, load);
        ASSERT_TRUE(ship) << ship.error().message;
        EXPECT_EQ(ship->width, hall->width) << people;
        EXPECT_EQ(ship->height, hall->height) << people;
        const auto hall_record = json_of(hall_file), ship_record = json_of(ship_file);
        for (const char* key : {"space", "at", "size", "turns"})
            EXPECT_EQ(ship_record.at(key), hall_record.at(key)) << people << " " << key;
        EXPECT_EQ(ship_record.at("picture"), people + "_ship.png");
        const auto speaker = read_speaker(people);
        ASSERT_TRUE(speaker) << speaker.error().message;
        for (const auto& frame : speaker->sheet->frames) {
            EXPECT_LE(speaker->at_x - frame.origin_x + frame.w, ship->width) << people;
            EXPECT_LE(speaker->at_y - frame.origin_y + frame.h, ship->height) << people;
        }
    }
}

// Holds a speaker built as a whole figure in its hall to what such a figure owes: each frame of
// its sprite inside the speaker's place over its terrain, none naming a colour the terrain turns or
// one of the toolkit's, and the frame it rests on first its standing one (the sheet's first).
void expect_a_whole_figure(const std::string& speaker, const std::string& terrain_name,
                           int side = 640) {
    const auto load = [](const std::string& file) { return picture_of("scenes/2d/", file); };
    const std::string terrain_file = "scenes/2d/" + terrain_name + ".json";
    const auto read = read_speaker(speaker);
    ASSERT_TRUE(read) << read.error().message;
    const auto terrain =
        games::supply::read_terrain_scene(text_of(terrain_file), terrain_file, load);
    ASSERT_TRUE(terrain) << terrain.error().message;
    const auto& sheet = *read->sheet;
    for (std::size_t i = 0; i < sheet.frames.size(); ++i) {
        const auto& frame = sheet.frames[i];
        const int left = read->at_x - frame.origin_x, top = read->at_y - frame.origin_y;
        EXPECT_GE(left, 0) << i;
        EXPECT_GE(top, 0) << i;
        EXPECT_EQ(frame.w, side) << i;
        EXPECT_EQ(frame.h, side) << i;
        EXPECT_LE(left + frame.w, terrain->width) << i;
        EXPECT_LE(top + frame.h, terrain->height) << i;
        // No colour of the runs the terrain turns: the figure must not flicker with the hall's
        // lights; and none of the last sixteen, the toolkit's.
        EXPECT_TRUE(std::ranges::none_of(frame.picture.pixels, [](std::uint8_t p) {
            return (p >= 176 && p <= 191) || p >= 240;
        })) << i;
    }
    const int idle = sheet.tag_index(read->idle);
    ASSERT_GE(idle, 0);
    const auto& first =
        sheet.frames[static_cast<std::size_t>(sheet.tags[static_cast<std::size_t>(idle)].from)];
    EXPECT_EQ(first.x, 0);
    EXPECT_EQ(first.y, 0);
}

TEST(long_ebb_talk, the_orrows_frames_lie_in_the_speakers_place) {
    SKIP_WITHOUT_LARGE_FILES();
    // The body at rest, breathing, speaking twice, scornful, nodding and counting.
    expect_a_whole_figure("orrow", "anvil");
}

TEST(long_ebb_talk, the_vellids_frames_lie_in_the_speakers_place) {
    SKIP_WITHOUT_LARGE_FILES();
    // The keeper at rest, breathing, speaking twice, reading, bowing, offering and listening.
    expect_a_whole_figure("vellid", "lectern");
}

TEST(long_ebb_talk, the_seshs_frames_lie_in_the_speakers_place) {
    SKIP_WITHOUT_LARGE_FILES();
    // The rider at rest, breathing, speaking, grinning, tossing the bones, asking its toll,
    // laughing and sly.
    expect_a_whole_figure("sesh", "shepherd");
}

TEST(long_ebb_talk, the_wardens_frames_lie_inside_the_speakers_place) {
    SKIP_WITHOUT_LARGE_FILES();
    // (It is seen from nearer than the others: its head and shoulders, a larger place.)
    expect_a_whole_figure("warden", "bridge", 816);
}

TEST(long_ebb_talk, the_talk_faces_draw_the_mark_of_a_figure_as_nothing) {
    const auto fonts = json_of("fonts/talk.json");
    ASSERT_EQ(fonts.size(), 4u);
    for (const auto& face : fonts)
        EXPECT_EQ(
            face.at("widths")[static_cast<std::size_t>('[' - face.at("first_char").get<int>())], 0)
            << face.at("atlas");
}

// ---------------------------------------------------------------- the graphs

TEST(long_ebb_talk, each_graph_is_read_by_the_engine_and_names_nodes_its_words_have) {
    for (const auto& who : speakers) {
        const auto read = read_talk(who.name);
        EXPECT_EQ(read.graph.bin, std::string("words/") + who.name + ".json");
        for (const int node : games::dialog::conversation_runner::nodes_used(read.graph))
            EXPECT_LT(static_cast<std::size_t>(node), read.words.nodes.size()) << who.name;
        for (const auto& [id, state] : read.graph.states) {
            if (state.node < 0)
                continue;
            EXPECT_LE(state.choices.size(), 2u) << who.name << " " << id;
            EXPECT_LE(state.list.size(), 8u) << who.name << " " << id;
        }
        EXPECT_EQ(read.graph.on_start_actions, std::vector<std::string>{"ebb:where"}) << who.name;
        ASSERT_FALSE(read.graph.on_end.empty());
        EXPECT_EQ(read.graph.on_end.back().actions, std::vector<std::string>{"ebb:settle"})
            << who.name;
    }
}

TEST(long_ebb_talk, every_state_that_speaks_is_reached_and_no_talk_stops_without_a_choice) {
    for (const auto& who : speakers) {
        const auto read = read_talk(who.name);
        const auto found = explore(read.graph, starts_of(read.graph));
        EXPECT_TRUE(found.dead_ends.empty())
            << who.name << ": a dead end at " << *found.dead_ends.begin();
        EXPECT_GT(found.ends, 0u) << who.name << ": no talk ends";
        for (const auto& [id, state] : read.graph.states)
            if (state.node >= 0) {
                EXPECT_TRUE(found.stopped_at.contains(id))
                    << who.name << " never stops at " << id << (found.bounded ? " (bounded)" : "");
            }
    }
}

// ---------------------------------------------------------------- the talks in the game

namespace {

/// The game started to a new game, on its first screen.
struct talk_game {
    explicit talk_game(const char* saves, const std::string& dir = game_dir)
        : run(fresh_dir(saves), dir) {}

    /// Starts the game and presses New game.
    ::testing::AssertionResult begin() {
        if (auto ok = run.start(); !ok)
            return ok;
        walk = std::make_unique<games::headless_run>(*run.session);
        if (!through_the_title(*walk))
            return ::testing::AssertionFailure() << "the title does not end";
        if (!new_game(*walk))
            return ::testing::AssertionFailure() << "a new game does not start";
        return ::testing::AssertionSuccess();
    }
    /// The conversation on top of the stack (null: the top is another screen).
    games::screens::conversation_screen* talk() {
        return dynamic_cast<games::screens::conversation_screen*>(run.session->screens().top());
    }
    /// Takes the talk to its end by the last option each state offers.
    void leave_talk() {
        for (int step = 0; step < 60 && talk(); ++step) {
            const auto count = option_count(talk()->runner());
            if (count == 0)
                break;
            talk()->pick(count - 1);
            walk->run_ticks(6);
        }
    }
    games::common::campaign_view_adapter view() {
        return games::common::campaign_view_adapter(*run.game);
    }
    template <class Service> Service& service() const {
        return *ext::service_ref<Service>(run.host->services());
    }

    long_ebb_run run;
    std::unique_ptr<games::headless_run> walk;
};

/// A talk with a species, opened as a system's page opens it (null: it does not open).
games::screens::conversation_screen* open_talk(talk_game& game, int species) {
    games::hooks::screen_args args;
    args.numbers["species"] = species;
    auto screen = game.run.game->make_named("talk", args);
    auto* const talk = dynamic_cast<games::screens::conversation_screen*>(screen.get());
    if (talk) {
        game.run.session->screens().push(std::move(screen));
        game.walk->run_ticks(4);
    }
    return talk;
}

/// Runs one of the game's actions as a talk with `species` would.
games::hooks::talk_result act(talk_game& game, int species, const std::string& name,
                              const std::string& arg) {
    auto view = game.view();
    games::hooks::talk_call call;
    call.species = species;
    call.name = name;
    call.arg = arg;
    call.vars = &view.vars();
    return game.service<games::hooks::talk_actions>().run(view, call);
}

/// Writes a screen's picture as a PNG, for a person to look at.
void write_picture(const std::string& file, const auto& picture) {
    if (const auto png = formats::encode_png(picture))
        std::ofstream(file, std::ios::binary)
            .write(reinterpret_cast<const char*>(png->data()),
                   static_cast<std::streamsize>(png->size()));
}

} // namespace

TEST(long_ebb_talk, a_new_game_begins_on_the_bridge_with_the_wardens_talk_in_the_room) {
    SKIP_WITHOUT_LARGE_FILES();
    talk_game game("starspeed_long_ebb_talk_new_game");
    ASSERT_TRUE(game.begin());
    ASSERT_EQ(game.walk->screen_name(), "room.bridge");
    ASSERT_TRUE(to_the_brief(*game.walk, *game.run.session));
    EXPECT_EQ(game.walk->screen_name(), "room.bridge") << "the talk is in the room, on no page";
    game.walk->run_ticks(6);
    const auto& picture = game.walk->picture();
    EXPECT_EQ(picture.width, 1920);
    EXPECT_EQ(picture.height, 1080);
    // A picture to look at, written only where a person asks for it.
    if (const char* file = std::getenv("EBB_TALK_PREVIEW"))
        write_picture(file, picture);
    ASSERT_TRUE(leave_the_talk(*game.walk, *game.run.session));
    EXPECT_EQ(game.walk->screen_name(), "cockpit")
        << "the cockpit, not the chart nor the menu the new game was started from";
    EXPECT_EQ(game.view().vars()["species.5.met"], 1);
    const auto* const cockpit =
        dynamic_cast<games::screens::combat_screen*>(game.run.session->screens().top());
    ASSERT_NE(cockpit, nullptr);
    EXPECT_TRUE(cockpit->docked_at().has_value()) << "the tug lies docked at the ark";
    // The chart is one key (N) from that cockpit.
    ASSERT_TRUE(press(*game.walk, "key:n"));
    game.walk->run_ticks(10);
    EXPECT_EQ(game.walk->screen_name(), "chart");
}

TEST(long_ebb_talk, each_people_opens_its_own_scene_and_each_picture_is_different) {
    SKIP_WITHOUT_LARGE_FILES();
    talk_game game("starspeed_long_ebb_talk_scenes");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(leave_the_talk(*game.walk, *game.run.session));
    ASSERT_EQ(game.walk->screen_name(), "cockpit");
    std::set<std::uint64_t> pictures;
    for (const auto& who : speakers) {
        ASSERT_NE(open_talk(game, who.number), nullptr) << who.name << ": the talk does not open";
        pictures.insert(game.walk->picture_hash());
        // Each people's screen beside the Warden's, where a person asks for pictures to look at.
        if (const char* file = std::getenv("EBB_TALK_PREVIEW")) {
            game.walk->run_ticks(6);
            write_picture(std::string(file) + "." + std::string(who.name) + ".png",
                          game.walk->picture());
        }
        game.leave_talk();
    }
    EXPECT_EQ(pictures.size(), 4u) << "four scenes, four pictures";
}

// ---------------------------------------------------------------- the speakers as sprites

namespace {

/// A speaker as its flip-book had it before it was a sprite: the sheet (scenes/2d/<name>.png then,
/// sprites/<name>.png now) by its SHA-256, and each of its frames, 640 by 640 and `across` to a
/// row, by the first sixteen digits of the SHA-256 of its pixels, row by row; and which of the
/// frames the flip-book's loop showed with the jaw open (the sprite's `talk`) and shut (its
/// `idle`). (The Warden's frames are not its flip-book's: it has a test of its own.)
struct old_flip_book {
    const char* name;
    int across;
    const char* sheet;
    std::vector<std::string> frames;
    std::set<int> talk, idle;
};

const std::array<old_flip_book, 3>& old_flip_books() {
    static const std::array<old_flip_book, 3> books{{
        {"vellid",
         4,
         "de451c6d787cf617a3ab5cd93ae6642a5a9ae507bceaaa1918d35717cb06be90",
         {"0278e29323fa7065", "5205ea50fdc5617e", "f5aac3003c42686f", "320e5ab518680fee",
          "717c04778cdc33c0", "cc21564d13f927a3", "fc0a65e34e13e069", "7b14dd7537d75150",
          "024dfb6bd195e692"},
         {2, 3, 4, 6},
         {0, 1, 5, 8}},
        {"orrow",
         4,
         "a2e9da142e96813657510381f99da751f8f3e212e5d730812339aa77f878eaa0",
         {"06b955f77a6533a9", "d9c12b0f310a981d", "a9e8c8d9eb6e938b", "e66f3855c950931f",
          "c2daf7340600d35d", "a8dc5968010fb748", "4842fbdbb48f9c1f", "e58c06b102e4669c"},
         {2, 3, 4, 6},
         {0, 1, 5}},
        {"sesh",
         4,
         "b5183cea15c76ad51f9c7b76fda320b6a9833726dbe3721ab9a22fcceec474eb",
         {"ed714e6af938e899", "33a9821c851f7df0", "f9df16fd844c4f13", "71e355caecd4c320",
          "8025ce8f285c7608", "1a014c99f0486242", "9ebe19f1e90515a9", "96fe847f0e56c656",
          "4d789c6cd6c37e22"},
         {2, 3, 4, 5, 6, 7},
         {0, 1}},
    }};
    return books;
}

/// The frame of the old flip-book that a sprite's frame was cut where (-1: none).
int old_frame_of(const old_flip_book& book, const games::animation::sprite_frame& frame) {
    if (frame.w != 640 || frame.h != 640 || frame.x % 640 != 0 || frame.y % 640 != 0 ||
        frame.x / 640 >= book.across)
        return -1;
    const int k = frame.y / 640 * book.across + frame.x / 640;
    return k < static_cast<int>(book.frames.size()) ? k : -1;
}

} // namespace

TEST(long_ebb_talk, each_speakers_sprite_shows_its_old_flip_books_frames_pixel_for_pixel) {
    SKIP_WITHOUT_LARGE_FILES();
    for (const auto& book : old_flip_books()) {
        SCOPED_TRACE(book.name);
        // The sheet is the flip-book's picture, byte for byte: the same pixels, the same palette.
        const auto bytes = text_of(std::string("sprites/") + book.name + ".png");
        EXPECT_EQ(
            core::sha256_hex({reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()}),
            book.sheet);
        const auto speaker = read_speaker(book.name);
        ASSERT_TRUE(speaker) << speaker.error().message;
        const auto& sheet = *speaker->sheet;
        // Put where the flip-book put its frames, on a scene of the same size.
        EXPECT_EQ(speaker->at_x, 640);
        EXPECT_EQ(speaker->at_y, 20);
        EXPECT_EQ(speaker->space_w, 1920);
        EXPECT_EQ(speaker->space_h, 1080);
        // Its colours are the terrain's (the game's palette), as the flip-book's were.
        const auto terrain_file = "scenes/2d/" +
                                  json_of("scenes/2d/" + std::string(book.name) + ".json")
                                      .at("terrain")
                                      .get<std::string>() +
                                  ".json";
        const auto terrain = games::supply::read_terrain_scene(
            text_of(terrain_file), terrain_file,
            [](const std::string& file) { return picture_of("scenes/2d/", file); });
        ASSERT_TRUE(terrain && terrain->pal && sheet.palette);
        for (int i = std::max(1, sheet.pal_first); i <= sheet.pal_last; ++i) {
            const auto& a = sheet.palette->colors[static_cast<std::size_t>(i)];
            const auto& b = terrain->pal->colors[static_cast<std::size_t>(i)];
            EXPECT_TRUE(a.r == b.r && a.g == b.g && a.b == b.b) << "colour " << i;
        }
        // Every frame the engine cut is one of the flip-book's, pixel for pixel; frames with the
        // jaw open in `talk`, shut in `idle`.
        const auto tag = [&](const std::string& name) -> const games::animation::sprite_tag& {
            const int at = sheet.tag_index(name);
            EXPECT_GE(at, 0) << name;
            return sheet.tags[static_cast<std::size_t>(std::max(at, 0))];
        };
        const auto& idle = tag(speaker->idle);
        const auto& talk = tag(speaker->talk);
        EXPECT_EQ(sheet.tags.size(), 2u);
        EXPECT_EQ(idle.from, 0);
        EXPECT_EQ(talk.from, idle.to + 1);
        EXPECT_EQ(talk.to + 1, static_cast<int>(sheet.frames.size()));
        std::set<int> shown_idle, shown_talk;
        for (int i = 0; i < static_cast<int>(sheet.frames.size()); ++i) {
            const auto& frame = sheet.frames[static_cast<std::size_t>(i)];
            const int old = old_frame_of(book, frame);
            ASSERT_GE(old, 0) << "frame " << i << " is not a frame of the old sheet";
            EXPECT_EQ(frame.origin_x, 0);
            EXPECT_EQ(frame.origin_y, 0);
            EXPECT_EQ(core::sha256_hex(frame.picture.pixels).substr(0, 16),
                      book.frames[static_cast<std::size_t>(old)])
                << "frame " << i << " (the old frame " << old << ")";
            (i <= idle.to ? shown_idle : shown_talk).insert(old);
        }
        EXPECT_EQ(shown_idle, book.idle);
        EXPECT_EQ(shown_talk, book.talk);
    }
}

TEST(long_ebb_talk, the_wardens_mouth_moves_as_it_speaks_and_rests_in_other_frames) {
    SKIP_WITHOUT_LARGE_FILES();
    const auto speaker = read_speaker("warden");
    ASSERT_TRUE(speaker) << speaker.error().message;
    const auto& sheet = *speaker->sheet;
    ASSERT_EQ(sheet.tags.size(), 2u);
    const auto shown = [&](const std::string& name) {
        std::map<std::pair<int, int>, int> places; // (a frame's place on the sheet, and its ticks)
        const auto& tag = sheet.tags[static_cast<std::size_t>(sheet.tag_index(name))];
        for (int i = tag.from; i <= tag.to; ++i) {
            const auto& frame = sheet.frames[static_cast<std::size_t>(i)];
            places[{frame.x, frame.y}] += frame.ticks;
        }
        return places;
    };
    const auto idle = shown(speaker->idle), talk = shown(speaker->talk);
    // The frames of its mouth's shapes are the talk's alone; it rests for a while on the few it shares.
    int only_talk = 0, spoken = 0, all = 0;
    for (const auto& [place, ticks] : talk) {
        all += ticks;
        if (!idle.contains(place)) {
            ++only_talk;
            spoken += ticks;
        }
    }
    EXPECT_GE(only_talk, 12);
    EXPECT_GT(spoken * 2, all);
    EXPECT_GE(idle.size(), 8u) << "it breathes, blinks and looks about";
}

TEST(long_ebb_talk, each_speaker_talks_while_a_nodes_words_come_up_and_rests_after) {
    SKIP_WITHOUT_LARGE_FILES();
    talk_game game("starspeed_long_ebb_talk_speakers");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(warden_page(*game.walk, *game.run.session, *game.run.game));
    // (The Warden's talk is on its own page, as a call would have it.)
    int again = 0;
    for (const int number : {5, 2, 3, 4}) {
        const auto& who = *std::ranges::find(speakers, number, &speaker::number);
        SCOPED_TRACE(who.name);
        if (number != 5) {
            game.leave_talk();
            ASSERT_NE(open_talk(game, number), nullptr);
        }
        auto* const talk = game.talk();
        ASSERT_NE(talk, nullptr);
        const auto* const view = talk->speaker_sprite();
        ASSERT_NE(view, nullptr) << "the speaker is a sprite";
        EXPECT_EQ(view->speaker().sprite, who.name);
        const auto& sheet = *view->speaker().sheet;
        const auto& idle = sheet.tags[static_cast<std::size_t>(sheet.tag_index("idle"))];
        const auto& talking = sheet.tags[static_cast<std::size_t>(sheet.tag_index("talk"))];
        const auto in = [&](const games::animation::sprite_tag& t) {
            return view->body().frame() >= t.from && view->body().frame() <= t.to;
        };
        // The first node's words are up: the speaker talks, for no longer than its words give,
        // going through more than one frame of its talk.
        ASSERT_TRUE(view->talking());
        std::set<int> frames;
        int ticks = 0;
        for (; view->talking() && ticks < 2000; ++ticks) {
            ASSERT_TRUE(in(talking)) << "tick " << ticks << ": frame " << view->body().frame();
            frames.insert(view->body().frame());
            ASSERT_TRUE(game.walk->run_ticks(1));
            ASSERT_EQ(game.talk(), talk);
        }
        EXPECT_LE(ticks, view->speaker().most);
        EXPECT_GT(frames.size(), 1u);
        // Then it rests on its standing frame while the player chooses, and plays its idle tag.
        EXPECT_EQ(view->body().frame(), idle.from);
        frames.clear();
        for (int rest = 0; rest < 700; ++rest) {
            ASSERT_FALSE(view->talking());
            ASSERT_TRUE(in(idle)) << "rest " << rest << ": frame " << view->body().frame();
            frames.insert(view->body().frame());
            ASSERT_TRUE(game.walk->run_ticks(1));
        }
        EXPECT_GT(frames.size(), 1u) << "it breathes";
        // An answer that leads on to another node's words: as they come up, the speaker talks
        // again (the translator takes the answer a few ticks after it is given).
        const auto* const before = talk->runner().current();
        talk->pick(0);
        for (int tick = 0; tick < 70 && game.talk() == talk; ++tick) {
            ASSERT_TRUE(game.walk->run_ticks(1));
            if (game.talk() == talk && talk->runner().current() != before &&
                talk->runner().node() >= 0) {
                // (The speaker takes its step at the start of a tick: it starts on the next.)
                ASSERT_TRUE(game.walk->run_ticks(1));
                ++again;
                EXPECT_TRUE(view->talking());
                EXPECT_TRUE(in(talking));
                break;
            }
        }
    }
    EXPECT_GT(again, 0) << "no first answer led on to more words";
}

TEST(long_ebb_talk, a_speaker_plays_the_same_frames_at_the_same_ticks_every_time) {
    SKIP_WITHOUT_LARGE_FILES();
    std::vector<std::vector<int>> played;
    for (int run = 0; run < 2; ++run) {
        talk_game game(run == 0 ? "starspeed_long_ebb_talk_same_a"
                                : "starspeed_long_ebb_talk_same_b");
        ASSERT_TRUE(game.begin());
        ASSERT_TRUE(warden_page(*game.walk, *game.run.session, *game.run.game));
        const auto* const view = game.talk()->speaker_sprite();
        ASSERT_NE(view, nullptr);
        auto& frames = played.emplace_back();
        for (int tick = 0; tick < 1600; ++tick) {
            frames.push_back(view->body().frame());
            ASSERT_TRUE(game.walk->run_ticks(1));
        }
    }
    EXPECT_EQ(played[0], played[1]);
}

// Pictures of each speaker's talk to look at, written only where a person asks for them
// (EBB_SPEAKER_SHOTS, a folder), of the game in EBB_SPEAKER_GAME (or this one): the talk at its
// 60th tick and at its 1500th (the first node's words said), and the hash of its picture at every
// fourth tick, in hashes.txt.
TEST(long_ebb_talk, pictures_of_each_speaker_talking_and_resting_where_asked) {
    const char* folder = std::getenv("EBB_SPEAKER_SHOTS");
    if (!folder || !*folder)
        GTEST_SKIP() << "EBB_SPEAKER_SHOTS names no folder";
    SKIP_WITHOUT_LARGE_FILES();
    const char* dir = std::getenv("EBB_SPEAKER_GAME");
    talk_game game("starspeed_long_ebb_talk_shots", dir && *dir ? std::string(dir) : game_dir);
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(warden_page(*game.walk, *game.run.session, *game.run.game));
    std::ofstream hashes(std::string(folder) + "/hashes.txt");
    for (const int number : {5, 2, 3, 4}) {
        const std::string name = std::ranges::find(speakers, number, &speaker::number)->name;
        if (number != 5) {
            game.leave_talk();
            ASSERT_NE(open_talk(game, number), nullptr);
        }
        for (int tick = 0; tick <= 1500; ++tick) {
            if (tick % 4 == 0)
                hashes << name << ' ' << tick << ' ' << std::hex << game.walk->picture_hash()
                       << std::dec << '\n';
            if (tick == 60 || tick == 1500)
                write_picture(std::string(folder) + "/" + name + "_" + std::to_string(tick) +
                                  ".png",
                              game.walk->picture());
            ASSERT_TRUE(game.walk->run_ticks(1));
        }
    }
}

TEST(long_ebb_talk, a_talk_names_the_trade_page_and_the_offers_table_is_the_games) {
    SKIP_WITHOUT_LARGE_FILES();
    talk_game game("starspeed_long_ebb_talk_trade");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(leave_the_talk(*game.walk, *game.run.session));
    const auto result = act(game, 2, "trade", "");
    EXPECT_TRUE(result.handled);
    EXPECT_EQ(result.follow_up, "trade");
    EXPECT_EQ(act(game, 2, "trade_special", "vellid_second").follow_up,
              "trade_special:vellid_second");
    games::hooks::screen_args args;
    args.numbers["species"] = 2;
    args.texts["table"] = "vellid_second";
    EXPECT_NE(game.run.game->make_named("trade", args), nullptr);
}

TEST(long_ebb_talk, where_says_where_the_talk_is_the_day_and_what_the_tug_holds) {
    SKIP_WITHOUT_LARGE_FILES();
    talk_game game("starspeed_long_ebb_talk_where");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(leave_the_talk(*game.walk, *game.run.session));
    auto& vars = game.view().vars();
    EXPECT_TRUE(act(game, 5, "ebb", "where").handled);
    EXPECT_EQ(vars["ebb.place"], 1) << "at Harbour with the Warden";
    act(game, 3, "ebb", "where");
    EXPECT_EQ(vars["ebb.place"], 0) << "the Orrow are not at Harbour";
    vars[games::long_ebb::meeting_variable] = 1;
    act(game, 5, "ebb", "where");
    EXPECT_EQ(vars["ebb.place"], 0) << "a meeting on a journey has no place";
    vars[games::long_ebb::meeting_variable] = 0;
    vars[games::long_ebb::day_variable] = 12;
    act(game, 5, "ebb", "where");
    EXPECT_EQ(vars["ebb.day"], 12);
    vars[games::long_ebb::day_variable] = 77;
    act(game, 5, "ebb", "where");
    EXPECT_EQ(vars["ebb.day"], 40);
    EXPECT_EQ(vars["have.tide_chart"], 0);
    EXPECT_EQ(vars["have.spares"], 29) << "the starting hold: four gnats, a hornet, a maul, six "
                                          "buoys, six plating, six seed cases, two pods, an Ebb "
                                          "clock and a range eye, and the Warden's Gunner";
    EXPECT_FALSE(vars.contains("have.fuel")) << "the tank is not a thing held";
}

TEST(long_ebb_talk, give_and_gift_move_goods_between_the_tug_and_the_talk) {
    SKIP_WITHOUT_LARGE_FILES();
    talk_game game("starspeed_long_ebb_talk_give");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(leave_the_talk(*game.walk, *game.run.session));
    auto& vars = game.view().vars();
    EXPECT_TRUE(act(game, 2, "ebb", "gift:ballast_ice:2").handled);
    EXPECT_EQ(game.run.game->hold_count_of("ballast_ice"), std::optional<long long>(2));
    EXPECT_EQ(vars["have.ballast_ice"], 2);
    EXPECT_TRUE(act(game, 2, "ebb", "give:ballast_ice:1").handled);
    EXPECT_EQ(game.run.game->hold_count_of("ballast_ice"), std::optional<long long>(1));
    EXPECT_EQ(vars["have.ballast_ice"], 1);
    act(game, 2, "ebb", "give:ballast_ice:9");
    EXPECT_EQ(game.run.game->hold_count_of("ballast_ice"), std::optional<long long>(0));
    EXPECT_FALSE(act(game, 2, "ebb", "give:no_such_thing:1").handled);
    EXPECT_FALSE(act(game, 2, "ebb", "give:ballast_ice:many").handled);
    EXPECT_FALSE(act(game, 2, "ebb", "give:ballast_ice").handled);
    EXPECT_FALSE(act(game, 2, "ebb", "no_such_action").handled);
}

TEST(long_ebb_talk, a_loan_is_lent_once_and_a_second_gift_of_it_is_not_made) {
    SKIP_WITHOUT_LARGE_FILES();
    talk_game game("starspeed_long_ebb_talk_loan_once");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(leave_the_talk(*game.walk, *game.run.session));
    auto& vars = game.view().vars();
    for (const char* loan : {"tide_chart", "keel_weld", "wake_line"}) {
        const std::string gift = std::string("gift:") + loan + ":1";
        EXPECT_TRUE(act(game, 2, "ebb", gift).handled) << loan;
        EXPECT_EQ(vars[std::string("have.") + loan], 1) << loan;
        // (Another route to the same loan: an oath, then a bounty.)
        EXPECT_TRUE(act(game, 2, "ebb", gift).handled) << loan;
        EXPECT_EQ(vars[std::string("have.") + loan], 1) << loan << ": still one";
        EXPECT_EQ(game.run.game->hold_count_of(loan), std::optional<long long>(1)) << loan;
    }
}

TEST(long_ebb_talk, a_fitted_part_given_leaves_its_socket_and_a_loose_one_goes_first) {
    SKIP_WITHOUT_LARGE_FILES();
    talk_game game("starspeed_long_ebb_talk_fitted");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(leave_the_talk(*game.walk, *game.run.session));
    auto& vars = game.view().vars();
    act(game, 2, "ebb", "where");
    const auto fitted = vars["have.star_compass"];
    ASSERT_GT(fitted, 0);
    EXPECT_TRUE(act(game, 2, "ebb", "give:star_compass:1").handled);
    EXPECT_EQ(vars["have.star_compass"], fitted - 1);
    {
        auto view = game.view();
        view.cargo().add(game.run.host->data().items->find("star_compass"), 1);
    }
    act(game, 2, "ebb", "where");
    EXPECT_EQ(vars["have.star_compass"], fitted);
    act(game, 2, "ebb", "give:star_compass:1");
    EXPECT_EQ(vars["have.star_compass"], fitted - 1);
    EXPECT_EQ(game.run.game->hold_count_of("star_compass"), std::optional<long long>(0))
        << "the loose one went first";
}

TEST(long_ebb_talk, a_toll_takes_the_loose_part_the_sesh_value_least) {
    SKIP_WITHOUT_LARGE_FILES();
    talk_game game("starspeed_long_ebb_talk_toll");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(leave_the_talk(*game.walk, *game.run.session));
    const auto& data = game.run.host->data();
    auto& vars = game.view().vars();
    const auto coil = data.items->find("spin_coil"), compass = data.items->find("star_compass");
    const auto& sesh = data.prices.at("sesh");
    const auto value = [&](int item) {
        const auto at = static_cast<std::size_t>(item);
        return sesh.buys[at] > 0 ? sesh.buys[at] : sesh.sells[at];
    };
    ASSERT_NE(value(coil), value(compass)) << "the two are told apart by their price";
    // The hold is cleared of parts, so only the two put in are loose.
    {
        auto view = game.view();
        for (const auto item : game.view().player_model().declared()->layout->parts)
            view.cargo().add(item, -static_cast<int>(view.cargo().count(item)));
        view.cargo().add(coil, 1);
        view.cargo().add(compass, 1);
    }
    act(game, 4, "ebb", "where");
    EXPECT_EQ(vars["have.spares"], 2);
    EXPECT_TRUE(act(game, 4, "ebb", "toll_part").handled);
    EXPECT_EQ(vars["have.spares"], 1);
    const auto cheaper = value(coil) < value(compass) ? coil : compass;
    EXPECT_EQ(game.run.game->hold_count_of(data.items->at(cheaper).id),
              std::optional<long long>(0));
    act(game, 4, "ebb", "toll_part");
    act(game, 4, "ebb", "toll_part");
    EXPECT_EQ(vars["have.spares"], 0) << "nothing loose, nothing goes (a fitted part is no toll)";
}

TEST(long_ebb_talk, refuel_treaty_settle_attack_and_peace_do_what_their_names_say) {
    SKIP_WITHOUT_LARGE_FILES();
    talk_game game("starspeed_long_ebb_talk_misc");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(leave_the_talk(*game.walk, *game.run.session));
    auto& world = game.run.game->world();
    auto& cargo = world.get<games::trade::ship_cargo>(games::ensure_player(world));
    cargo.fuel = 100;
    EXPECT_TRUE(act(game, 5, "ebb", "refuel").handled);
    EXPECT_EQ(cargo.fuel, 360);
    auto& vars = game.view().vars();
    EXPECT_TRUE(act(game, 2, "ebb", "treaty:3:1").handled);
    EXPECT_EQ(vars["species.3.treaty"], 1);
    EXPECT_TRUE(act(game, 2, "ebb", "treaty:3:0").handled);
    EXPECT_EQ(vars["species.3.treaty"], 0);
    EXPECT_FALSE(act(game, 2, "ebb", "treaty:3:2").handled);
    vars["species.4.standing"] = 99;
    EXPECT_TRUE(act(game, 4, "ebb", "settle").handled);
    EXPECT_EQ(vars["species.4.met"], 1);
    EXPECT_LE(vars["species.4.standing"], 99);
    act(game, 4, "ebb", "attack");
    EXPECT_EQ(vars["hostile"], 2);
    act(game, 4, "ebb", "peace");
    EXPECT_EQ(vars["hostile"], 0);
    EXPECT_EQ(act(game, 5, "ending", "").follow_up, "ending");
}

TEST(long_ebb_talk, what_was_learned_in_a_talk_is_kept_by_a_save) {
    SKIP_WITHOUT_LARGE_FILES();
    talk_game game("starspeed_long_ebb_talk_save");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(leave_the_talk(*game.walk, *game.run.session));
    game.view().vars()["ebb.knows_days"] = 1;
    const auto file = fresh_dir("starspeed_long_ebb_talk_saved") / "talk.json";
    ASSERT_TRUE(game.run.game->save_to(file));
    game.view().vars()["ebb.knows_days"] = 0;
    const auto loaded = game.run.game->load_from(file);
    ASSERT_TRUE(loaded) << loaded.error().message;
    EXPECT_EQ(game.view().vars()["ebb.knows_days"], 1);
}

TEST(long_ebb_talk, what_the_tug_holds_is_read_afresh_as_a_talk_opens_and_before_each_choice) {
    SKIP_WITHOUT_LARGE_FILES();
    talk_game game("starspeed_long_ebb_talk_refresh");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(leave_the_talk(*game.walk, *game.run.session));
    auto& vars = game.view().vars();
    {
        auto view = game.view();
        view.cargo().add(game.run.host->data().items->find("tide_chart"), 1);
    }
    // The hook, asked directly, makes the variable from the hold.
    vars["have.tide_chart"] = 0;
    {
        auto view = game.view();
        game.service<games::hooks::talk_actions>().refresh(view, vars);
    }
    EXPECT_EQ(vars["have.tide_chart"], 1);
    // A talk that is opened has it, and a change of the hold in the middle of the talk is seen at
    // the next choice.
    vars["have.tide_chart"] = 0;
    ASSERT_NE(open_talk(game, 5), nullptr);
    EXPECT_EQ(vars["have.tide_chart"], 1);
    {
        auto view = game.view();
        view.cargo().add(game.run.host->data().items->find("tide_chart"), 2);
    }
    ASSERT_GT(option_count(game.talk()->runner()), 0u);
    game.talk()->pick(option_count(game.talk()->runner()) - 1);
    game.walk->run_ticks(80);
    EXPECT_EQ(vars["have.tide_chart"], 3);
}

TEST(long_ebb_talk, the_script_counts_the_wagers_the_sesh_talk_tells_it_of) {
    SKIP_WITHOUT_LARGE_FILES();
    talk_game game("starspeed_long_ebb_talk_wager");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(leave_the_talk(*game.walk, *game.run.session));
    auto& vars = game.view().vars();
    EXPECT_TRUE(act(game, 4, "mod.long-ebb.wager", "won").handled);
    EXPECT_TRUE(act(game, 4, "mod.long-ebb.wager", "won").handled);
    EXPECT_TRUE(act(game, 4, "mod.long-ebb.wager", "lost").handled);
    EXPECT_EQ(vars["mod.long-ebb.wagers_won"], 2);
    EXPECT_EQ(vars["mod.long-ebb.wagers_lost"], 1);
    EXPECT_FALSE(act(game, 4, "mod.long-ebb.wager", "drawn").handled);
}

// ---------------------------------------------------------------- an Ebb clock given away

TEST(long_ebb_talk,
     the_vellids_line_that_gives_an_ebb_clock_is_offered_only_where_the_dial_keeps_one_that_works) {
    // The Vellid who have grown cold (a standing of 18 or more) start at their state "cold", whose
    // one line gives an Ebb clock away. The line reads what the game's code counts as giveable: the
    // loose Ebb clocks and the working ones but one, and none where none works.
    const auto vellid = read_talk("vellid");
    const auto offered = [&](std::int64_t working, std::int64_t loose, std::int64_t broken = 0) {
        vars_map vars{{"species.2.standing", 20},
                      {"have.star_compass", working + loose + broken},
                      {"have.working.star_compass", working},
                      {"have.giveable.star_compass", working >= 1 ? loose + working - 1 : 0}};
        games::dialog::conversation_runner runner(vellid.graph, vars,
                                                  [](const std::string&, vars_map&) {});
        EXPECT_NE(runner.current(), nullptr);
        EXPECT_EQ(runner.current()->id, "cold");
        return runner.lines().size();
    };
    EXPECT_EQ(offered(0, 0), 0u) << "no Ebb clock at all";
    EXPECT_EQ(offered(1, 0), 0u) << "the one that works is the dial's: it stays";
    EXPECT_EQ(offered(1, 0, 1), 0u) << "a second that is broken does not count for the dial";
    EXPECT_EQ(offered(0, 3), 0u) << "none works: the line is no help to a dark dial";
    EXPECT_EQ(offered(1, 1), 1u) << "a loose one may go and the fitted one that works stays";
    EXPECT_EQ(offered(2, 0), 1u) << "two work: one may go and the dial keeps one";
    EXPECT_EQ(offered(4, 1), 1u);
}

TEST(long_ebb_talk, the_tug_counts_the_ebb_clocks_that_work_as_the_dial_does) {
    SKIP_WITHOUT_LARGE_FILES();
    talk_game game("starspeed_long_ebb_talk_working");
    ASSERT_TRUE(game.begin());
    ASSERT_TRUE(leave_the_talk(*game.walk, *game.run.session));
    auto& vars = game.view().vars();
    const auto compass = game.run.host->data().items->find("star_compass");
    auto view = game.view();
    auto* const ship = view.player_model().declared();
    ASSERT_NE(ship, nullptr);
    const auto count = [&] {
        act(game, 2, "ebb", "where");
        return vars["have.working.star_compass"];
    };
    // The starting tug has one Ebb clock in its eyes' bay, working, and one loose: that one can go.
    EXPECT_EQ(count(), 1);
    EXPECT_EQ(vars["have.star_compass"], 2);
    EXPECT_EQ(vars["have.giveable.star_compass"], 1);
    // Another loose in the hold is not the dial's either, but it can be given.
    view.cargo().add(compass, 1);
    EXPECT_EQ(count(), 1);
    EXPECT_EQ(vars["have.star_compass"], 3);
    EXPECT_EQ(vars["have.giveable.star_compass"], 2);
    // The fitted one not working (as the rules read a part that is there and not working) is
    // aboard and does not count, and with none that works none can go.
    int first = -1;
    for (std::size_t i = 0; i < ship->bays[4].size() && first < 0; ++i)
        if (ship->bays[4][i].part == compass)
            first = static_cast<int>(i);
    ASSERT_GE(first, 0);
    ship->bays[4][static_cast<std::size_t>(first)].working = false;
    EXPECT_EQ(count(), 0);
    EXPECT_EQ(vars["have.star_compass"], 3);
    EXPECT_EQ(vars["have.giveable.star_compass"], 0);
    // A hit takes a part out of its socket: it is gone from the count of what is aboard too.
    ship->bays[4][static_cast<std::size_t>(first)].part = -1;
    ship->bays[4][static_cast<std::size_t>(first)].hit = true;
    EXPECT_EQ(count(), 0);
    EXPECT_EQ(vars["have.star_compass"], 2);
    // Fitted again: it works.
    ship->bays[4][static_cast<std::size_t>(first)].part = compass;
    ship->bays[4][static_cast<std::size_t>(first)].hit = false;
    ship->refresh();
    EXPECT_EQ(count(), 1);
}

namespace {

/// What starting the game says when its conversations' index is changed by `change`, mounted over
/// the pack's: empty if it starts.
std::string start_message_with(const char* saves, const std::function<void(json&)>& change) {
    long_ebb_run run(fresh_dir(saves));
    json index = json_of("dialog/conversations.json");
    change(index);
    auto over = std::make_unique<vfs::memory_source>();
    over->add("dialog/conversations.json", index.dump());
    // (A terrain scene of another size than the ship terrains: the pack's picture of the ending.)
    over->add("scenes/2d/odd.json", R"({"kind": "terrain", "picture": "ending_cast.png"})");
    run.files.mount("changed", std::move(over));
    const auto started = run.start();
    return started ? std::string() : std::string(started.message());
}

} // namespace

TEST(long_ebb_talk, a_ship_terrain_needs_a_terrain_and_the_size_of_it) {
    SKIP_WITHOUT_LARGE_FILES();
    EXPECT_EQ(start_message_with("starspeed_long_ebb_ship_terrain_ok", [](json&) {}), "");
    const auto lone = start_message_with("starspeed_long_ebb_ship_terrain_lone", [](json& index) {
        index[0].erase("terrain");
        index[0].erase("terrain_number");
    });
    EXPECT_NE(lone.find("'ship_terrain'"), std::string::npos) << lone;
    EXPECT_NE(lone.find("no 'terrain'"), std::string::npos) << lone;
    const auto odd = start_message_with("starspeed_long_ebb_ship_terrain_odd", [](json& index) {
        index[0]["ship_terrain"] = "odd";
    });
    EXPECT_NE(odd.find("is not the size of its 'terrain'"), std::string::npos) << odd;
}

namespace {

/// The first system of the world in the order of the cluster's file.
const games::star_system_info* first_system(games::common::campaign& game) {
    for (const auto [e, info] : game.world().view<const games::star_system_info>().each())
        if (info.index == 0)
            return &info;
    return nullptr;
}

/// Opens a try of a talk alone on the session, and gives it a few ticks.
games::screens::conversation_screen* tried(long_ebb_run& run, const std::string& name,
                                           const std::string& given) {
    std::string why;
    auto made = run.game->try_talk(name, given, why);
    EXPECT_TRUE(made) << why;
    auto* const talk = dynamic_cast<games::screens::conversation_screen*>(made.get());
    if (!talk)
        return nullptr;
    auto& stack = run.session->screens();
    while (!stack.empty())
        stack.pop();
    stack.push(std::move(made));
    run.host->requests()->drop_openings(); // (as the launcher does: no scene is played over it)
    for (int i = 0; i < 20; ++i)
        run.session->tick();
    return talk;
}

} // namespace

TEST(long_ebb_talk, a_system_given_to_a_tried_talk_stays_as_given_after_an_answer) {
    long_ebb_run run(fresh_dir("starspeed_ebb_tried_system_test"));
    ASSERT_TRUE(run.start());
    auto* const talk = tried(run, "orrow", R"({"system.0.surveyed": 7, "species.3.met": 0})");
    ASSERT_NE(talk, nullptr);
    ASSERT_NE(first_system(*run.game), nullptr);
    EXPECT_EQ(first_system(*run.game)->trailer[2], 7);
    ASSERT_NE(talk->runner().current(), nullptr);
    const auto opening = talk->runner().current()->id;
    run.session->tap("key:return");
    for (int i = 0; i < 40; ++i)
        run.session->tick();
    ASSERT_NE(talk->runner().current(), nullptr);
    EXPECT_NE(talk->runner().current()->id, opening); // (the answer was taken)
    EXPECT_EQ(first_system(*run.game)->trailer[2], 7);
}

TEST(long_ebb_talk, what_the_ship_carries_is_as_given_to_a_tried_talk_that_carries_it) {
    games::hooks::game_data carrying; // (the game reads it until it goes)
    // (A talk with no action as it opens: nothing else would give the values again.)
    long_ebb_run run(fresh_dir("starspeed_ebb_tried_stores_test"),
                     std::string(STARSPEED_SOURCE_DIR) + "/packs/examples/small-trade");
    ASSERT_TRUE(run.start());
    carrying = run.host->data();
    carrying.program.talks_carry_ship_stores = true;
    run.game->use_game_data(carrying);
    auto* const talk = tried(run, "wickers", R"({"hs_missile_chassis": 9})");
    ASSERT_NE(talk, nullptr);
    auto& world = run.game->world();
    for (const auto player : world.view<games::player_tag>()) {
        EXPECT_EQ(world.get<games::variables>(player).get("hs_missile_chassis"), 9);
        EXPECT_EQ(world.get<games::trade::ship_cargo>(player).missiles, 9);
    }
}

TEST(long_ebb_talk, nothing_of_a_tried_talk_is_saved_in_either_form) {
    const auto saves = fresh_dir("starspeed_ebb_tried_saves_test");
    long_ebb_run run(saves);
    ASSERT_TRUE(run.start());
    ASSERT_NE(tried(run, "orrow", {}), nullptr);
    const auto kept = run.game->save_to(saves / "tried.json");
    const auto exported = run.game->export_original_save(saves / "TRIED.SAV");
    ASSERT_FALSE(kept);
    ASSERT_FALSE(exported);
    EXPECT_EQ(exported.error().message, kept.error().message);
    EXPECT_NE(exported.error().message.find("nothing of it is saved"), std::string::npos);
}
