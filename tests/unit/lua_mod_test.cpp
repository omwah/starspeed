// Loading mods written in Lua, and what they are given of the game.
#include "games/builtin_modules.h"
#include "games/common/campaign/game_data_files.h"
#include "games/common/combat/enemy_species.h"
#include "games/common/combat/species_makers.h"
#include "games/common/hooks/combat_rules.h"
#include "games/common/hooks/ending_rules.h"
#include "games/common/hooks/events.h"
#include "games/common/hooks/fight_rules.h"
#include "games/common/hooks/menu_lines.h"
#include "games/common/hooks/mining_rules.h"
#include "games/common/hooks/page_keys.h"
#include "games/common/hooks/species_rules.h"
#include "games/common/hooks/talk_actions.h"
#include "games/common/hooks/trade_rules.h"
#include "games/common/hooks/traits.h"
#include "games/common/hooks/travel_rules.h"
#include "games/common/hooks/world_events.h"
#include "games/common/screens/mod_page.h"
#include "games/common/script/lua_hooks.h"
#include "games/common/script/lua_mod_loader.h"
#include "games/common/script/lua_species.h"
#include "games/common/trade/item_table.h"
#include "games/common/world/components.h"
#include "games/dos16/combat/world.h"
#include "games/dos16/script/lua_flat_fight.h"
#include "games/originals/combat/original_species.h"
#include "games/wide/room/room_director.h"
#include "games/wide/room/room_script.h"
#include "games/wide/scene3d/scene3d_director.h"
#include "games/wide/scene3d/scene3d_script.h"
#include "games/wide/supply/sprite_json.h"
#include "input/input.h"
#include "temp_root.h"
#include "wide_fight_toys.h"

#include <algorithm>
#include <deque>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <lua.h>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;
namespace ext = starspeed::ext;
namespace core = starspeed::core;
namespace hooks = starspeed::games::hooks;
namespace screens = starspeed::games::screens;
namespace games_ui = starspeed::games::ui;
using starspeed::games::script::lua_mod_loader;
using starspeed::games::script::lua_sources;

/// A module's host that keeps nothing but what is registered on the events.
class listening_host final : public hooks::mod_host {
public:
    listening_host(ext::context& context, starspeed::games::ui::action_registry& actions)
        : context_(context), actions_(actions) {}
    std::string_view id() const override { return context_.current_mod(); }
    hooks::game_kind kind() const override { return hooks::game_kind::original; }
    ext::context& context() override { return context_; }
    core::result<void> register_action(starspeed::games::ui::binding_entry action) override {
        return actions_.add(id(), std::move(action));
    }
    void register_flight_layer(starspeed::games::controls::flight_layer_spec) override {}
    void register_species_maker(std::string name,
                                starspeed::games::combat::species_makers::maker make) override {
        makers_->add(std::move(name), std::move(make));
    }
    void
    register_species_from_files(std::string,
                                starspeed::games::combat::species_makers::file_maker) override {}
    core::result<void> register_ship_stats(std::string_view) override { return {}; }
    std::shared_ptr<const starspeed::games::combat::species_makers>
    species_maker_catalog() const override {
        return makers_;
    }
    void register_aftermath(std::string, hooks::species_handlers::aftermath) override {}
    void register_spared_base(std::string, hooks::species_handlers::spared_base) override {}
    void register_story_event(std::string, hooks::species_handlers::story_event) override {}
    void register_stock_rule(std::string, hooks::species_handlers::stock_rule) override {}
    void register_fight_sheet(hooks::species_handlers::fight_sheet) override {}
    void register_talk_extras(hooks::species_handlers::talk_extras) override {}
    std::shared_ptr<const hooks::species_handlers> species_handler_catalog() const override {
        return {};
    }
    core::result<void> add_data(std::string_view, std::string_view) override { return {}; }

private:
    ext::context& context_;
    starspeed::games::ui::action_registry& actions_;
    std::shared_ptr<starspeed::games::combat::species_makers> makers_ =
        std::make_shared<starspeed::games::combat::species_makers>();
};

/// Mods on disk, loaded as the program loads them.
class lua_mods : public ::testing::Test {
protected:
    void SetUp() override {
        root_ = starspeed::test_files::temp_root() /
                ("starspeed_lua_" +
                 std::string(::testing::UnitTest::GetInstance()->current_test_info()->name()));
        fs::remove_all(root_);
        hooks::species_traits fel;
        fel.number = 2;
        fel.name = "fel";
        data_.species_list.push_back(fel);
        data_.clusters.emplace_back().number = 1;
        data_.clusters.emplace_back().number = 2;
    }
    void TearDown() override { fs::remove_all(root_); }

    void file(const std::string& mod, const std::string& name, const std::string& text) {
        fs::create_directories((root_ / mod / name).parent_path());
        std::ofstream(root_ / mod / name, std::ios::binary) << text;
    }
    ext::found_mod found(const std::string& id, const std::string& entry = {}) {
        ext::found_mod mod;
        mod.manifest.id = id;
        mod.manifest.kind = ext::mod_kind::lua;
        mod.manifest.entry = entry;
        mod.dir = root_ / id;
        return mod;
    }
    core::result<void> load(const std::vector<ext::found_mod>& mods) {
        lua_sources sources;
        sources.stream = stream_;
        sources.make_host = [this](ext::context& c) -> std::unique_ptr<hooks::mod_host> {
            return std::make_unique<listening_host>(c, actions_);
        };
        sources.dock_ship = [](std::string_view port, std::string& why) {
            why = "no such port";
            return port == "home.dock";
        };
        sources.docked_port = [this] { return port_; };
        sources.variables = [this] { return playing_ ? &vars_ : nullptr; };
        sources.texts = [this] { return playing_ ? &texts_ : nullptr; };
        sources.hold_count = [this](std::string_view item,
                                    std::string& why) -> std::optional<long long> {
            why = playing_ ? "there is no such item" : "nothing is played";
            const auto it = hold_.find(std::string(item));
            return playing_ && it != hold_.end() ? std::optional<long long>(it->second)
                                                 : std::nullopt;
        };
        sources.ship_socket = [](std::string_view bay,
                                 int index) -> std::optional<lua_sources::socket_view> {
            if (bay == "engine" && index == 0)
                return lua_sources::socket_view{"drive", true, false};
            if (bay == "engine" && index == 1)
                return lua_sources::socket_view{"", false, true};
            return std::nullopt;
        };
        sources.colour_names = [] {
            static const starspeed::games::ui::colour_names named{{"gold", {240, 201, 61}}};
            return &named;
        };
        sources.chart_mark = [this](std::string_view, int system, const auto& mark) {
            if (mark)
                marks_[system] = *mark;
            return true;
        };
        sources.has_model = [this](std::string_view model) { return models_.contains(model); };
        sources.read_file = [this](const std::string& path) -> core::result<std::string> {
            ++files_read_;
            const auto held = files_.find(path);
            if (held == files_.end())
                return core::fail(core::errc::not_found, "there is no such file");
            return held->second;
        };
        sources.data = &data_;
        sources.game_module = "starspeed.some-game";
        sources.script_instructions = script_instructions_;
        sources.log = [this](std::string_view mod, std::string_view line) {
            log_.push_back(std::string(mod) + ": " + std::string(line));
        };
        sources.parts.assign(starspeed::games::builtin_script_parts().begin(),
                             starspeed::games::builtin_script_parts().end());
        sources.worlds.assign(starspeed::games::builtin_script_worlds().begin(),
                              starspeed::games::builtin_script_worlds().end());
        loader_ = std::make_shared<lua_mod_loader>(std::move(sources), mods);
        modules_.register_kind(loader_);
        std::vector<ext::mod_manifest> manifests;
        for (const auto& mod : mods)
            manifests.push_back(mod.manifest);
        return modules_.load(std::move(manifests), context_);
    }
    core::result<void> load_one(const std::string& source) {
        file("m", "main.lua", source);
        return load({found("m")});
    }
    core::result<void> load_experimental(const std::string& source) {
        file("m", "main.lua", source);
        auto mod = found("m");
        mod.manifest.experimental = true;
        return load({mod});
    }
    template <class Event> bool publish(Event e) { return events_.publish(e); }

    fs::path root_;
    core::shared_rng stream_{5};
    ext::registry services_;
    ext::event_bus events_;
    ext::context context_{services_, events_};
    ext::module_loader modules_;
    std::shared_ptr<lua_mod_loader> loader_;
    std::uint64_t script_instructions_ = 0; ///< the game's limit on a call (0: none)
    std::map<std::string, std::string> files_; ///< the game's files, which `ss.data` reads
    int files_read_ = 0;
    hooks::game_data data_;
    starspeed::games::ui::action_registry actions_;
    hooks::variable_map vars_;
    starspeed::games::text_map texts_;
    std::map<std::string, long long> hold_; ///< what `ss.hold.count` sees, by item id
    bool playing_ = true;
    std::string port_;                                     ///< the docking port that holds the ship
    std::set<std::string, std::less<>> models_{"ships:1"}; ///< what `ss.has_model` finds
    std::map<int, starspeed::games::screens::chart_mark> marks_; ///< what `ss.chart_mark` put
    std::vector<std::string> log_;
};

TEST_F(lua_mods, mark_the_chart_in_entries_in_red_green_and_blue_and_by_name) {
    namespace ui = starspeed::games::ui;
    ASSERT_TRUE(load_experimental(R"(
        local ss = starspeed
        ss.on("game_loaded", function()
            ss.chart_mark(1, {text = "A", colour = 12, name_colour = 9})
            ss.chart_mark(2, {text = "B", colour = {180 / 2, 200, 110}, name_colour = "gold"})
            print(pcall(ss.chart_mark, 3, {text = "C", colour = "tin"}))
            print(pcall(ss.chart_mark, 3, {text = "C", colour = 256}))
        end))"));
    publish(hooks::game_loaded{});
    EXPECT_EQ(marks_.at(1).colour, 12);
    EXPECT_EQ(marks_.at(1).name_colour, 9);
    EXPECT_EQ(marks_.at(2).colour, ui::own_colour({90, 200, 110}));
    EXPECT_EQ(marks_.at(2).name_colour, ui::own_colour({240, 201, 61}));
    EXPECT_FALSE(marks_.contains(3));
    ASSERT_EQ(log_.size(), 2u);
    EXPECT_NE(log_[0].find("\"tin\""), std::string::npos) << log_[0];
}

TEST_F(lua_mods, run_their_entry_when_they_load) {
    file("first", "main.lua", "print('first here', require('part'))");
    file("first", "part.lua", "return 'with a part'");
    file("second", "scripts/start.lua", "print('second here')");
    const auto loaded = load({found("first"), found("second", "scripts/start.lua")});
    ASSERT_TRUE(loaded) << loaded.error().message;
    EXPECT_EQ(log_,
              (std::vector<std::string>{"first: first here\twith a part", "second: second here"}));
    EXPECT_EQ(modules_.player_loaded(), (std::vector<std::string>{"first", "second"}));
    EXPECT_TRUE(modules_.skipped().empty());
    EXPECT_EQ(stream_.state(), 5u);
}

TEST_F(lua_mods, stop_the_loading_when_one_fails) {
    file("bad", "main.lua", "local x\nreturn x.y");
    file("good", "main.lua", "print('loaded')");
    const auto loaded = load({found("bad"), found("good")});
    ASSERT_FALSE(loaded);
    EXPECT_NE(loaded.error().message.find("mod 'bad': bad/main.lua:2:"), std::string::npos)
        << loaded.error().message;
    EXPECT_TRUE(modules_.player_loaded().empty());
}

TEST_F(lua_mods, need_their_entry_among_their_own_files) {
    file("m", "main.lua", "");
    file("other", "main.lua", "");
    for (const std::string entry :
         {"none.lua", "../other/main.lua", "/etc/hostname", "..\\other\\main.lua"}) {
        const auto loaded = load({found("m", entry)});
        ASSERT_FALSE(loaded) << entry;
        EXPECT_NE(loaded.error().message.find("mod 'm'"), std::string::npos)
            << loaded.error().message;
    }
}

TEST_F(lua_mods, read_any_variable_and_write_their_own) {
    vars_["species.2.standing"] = 12;
    const auto loaded = load_one(R"(
        local ss = starspeed
        ss.on("game_loaded", function()
            ss.vars.set("count", ss.vars.get("species.2.standing"))
            print(ss.vars.add("mod.m.count", 3), ss.vars.get("mod.m.count"), ss.vars.get("count"), ss.vars.get("none"))
            for _, name in ipairs{"mod.other.count", "race.2.standing"} do
                print((select(2, pcall(ss.vars.set, name, 1))))
            end
            print(pcall(ss.vars.set, "count", 1.5) == false, pcall(ss.vars.add, "count", "x") == false)
        end))");
    ASSERT_TRUE(loaded) << loaded.error().message;
    publish(hooks::game_loaded{});
    EXPECT_EQ(vars_.at("mod.m.count"), 15);
    EXPECT_EQ(vars_.at("species.2.standing"), 12);
    EXPECT_EQ(vars_.size(), 2u);
    ASSERT_EQ(log_.size(), 4u) << log_.front();
    EXPECT_EQ(log_[0], "m: 15\t15\t0\t0");
    EXPECT_NE(log_[1].find("another mod's"), std::string::npos) << log_[1];
    EXPECT_NE(log_[2].find("'race.2.standing' is now 'species.2.standing'"), std::string::npos)
        << log_[2];
    EXPECT_EQ(log_[3], "m: true\ttrue");
}

TEST_F(lua_mods, read_the_ships_sockets_and_the_hold_but_not_change_them) {
    hold_["ore"] = 12;
    ASSERT_TRUE(load_one(R"(
        local ss = starspeed
        ss.on("game_loaded", function()
            local a, b = ss.ship.socket("engine", 1), ss.ship.socket("engine", 2)
            print(a.part, a.working, a.hit, b.part, b.working, b.hit)
            print(ss.ship.socket("engine", 3), ss.ship.socket("hold", 1), ss.ship.socket("engine", 0))
            print(ss.hold.count("ore"))
            print((select(2, pcall(ss.hold.count, "gold"))))
            print(pcall(ss.ship.socket, "engine", "x") == false, ss.ship.set == nil, ss.hold.add == nil)
        end))"));
    publish(hooks::game_loaded{});
    ASSERT_EQ(log_.size(), 5u);
    EXPECT_EQ(log_[0], "m: drive\ttrue\tfalse\tnil\tfalse\ttrue");
    EXPECT_EQ(log_[1], "m: nil\tnil\tnil");
    EXPECT_EQ(log_[2], "m: 12");
    EXPECT_NE(log_[3].find("'gold', because there is no such item"), std::string::npos) << log_[3];
    EXPECT_EQ(log_[4], "m: true\ttrue\ttrue");
    // With no game being played there is nothing to count.
    log_.clear();
    playing_ = false;
    publish(hooks::game_loaded{});
    EXPECT_FALSE(log_.empty());
}

TEST_F(lua_mods, have_no_variables_without_a_game) {
    playing_ = false;
    const auto loaded = load_one("starspeed.vars.get('x')");
    ASSERT_FALSE(loaded);
    EXPECT_NE(loaded.error().message.find("no game is being played"), std::string::npos)
        << loaded.error().message;
    EXPECT_TRUE(vars_.empty());
}

TEST_F(lua_mods, hear_every_event_with_what_it_tells) {
    // (The talk events are experimental: the mod says so.)
    const auto loaded = load_experimental(R"(
        local ss = starspeed
        local function show(name)
            ss.on(name, function(e)
                local told = {}
                for k, v in ss.sorted_pairs(e) do
                    told[#told + 1] = k .. "=" .. (type(v) == "table" and table.concat(v, ",") or tostring(v))
                end
                print(name, table.concat(told, " "))
            end)
        end
        for _, name in ipairs{"game_started", "game_loaded", "before_save", "leg_flown", "system_reached",
                              "before_encounter", "talk_opened", "talk_said", "talk_chose", "talk_action",
                              "talk_closed", "fight_started",
                              "fight_ended", "trade_completed", "trade_button", "deposit_mined",
                              "screen_opened", "screen_closed", "game_saved", "before_ending",
                              "ending_reached", "chart_opened", "chart_closed", "journey_chosen",
                              "departed", "time_passed", "meeting", "drive_exit", "arrived",
                              "dock_approach", "docked", "undocked", "craft_launched",
                              "craft_recalled", "flight_mark", "flight_frame", "timer_ended",
                              "cockpit_opened", "ship_destroyed",
                              "ship_lost", "ship_hit", "enemy_destroyed", "talk_left",
                              "trade_opened", "trade_closed", "trade_refused", "mining_failed",
                              "hold_changed", "part_fitted", "part_removed", "standing_changed",
                              "base_beaten", "system_changed", "scene3d_started",
                              "scene3d_ended", "scene3d_choice", "room_entered", "room_clicked",
                              "room_choice", "room_left", "encounter_started",
                              "encounter_ended", "call_hung_up", "call_missed"} do show(name) end)");
    ASSERT_TRUE(loaded) << loaded.error().message;
    publish(hooks::game_started{2});
    publish(hooks::game_loaded{});
    publish(hooks::before_save{});
    publish(hooks::leg_flown{40});
    publish(hooks::system_reached{{7}});
    publish(hooks::before_encounter{3, 2});
    publish(hooks::talk_opened{4, 1, {6}, "g", 90, "A", "B"});
    publish(hooks::talk_said{4, "g", "s", 2, "words", {"x", "3"}});
    publish(hooks::talk_chose{4, "g", "s", 1, 8, "yes"});
    publish(hooks::talk_action{"give", "5"});
    publish(hooks::talk_closed{4});
    publish(hooks::fight_started{3, 1});
    publish(hooks::fight_ended{3, 1, true, "won"});
    publish(hooks::trade_completed{5, {1, 2}, {9}});
    publish(hooks::trade_button{4, "raise"});
    publish(hooks::deposit_mined{{6}, 4});
    publish(hooks::screen_opened{"chart", false});
    publish(hooks::screen_closed{"cockpit", true});
    publish(hooks::game_saved{"cockpit"});
    publish(hooks::before_ending{"haven"});
    publish(hooks::ending_reached{"haven"});
    publish(hooks::chart_opened{3});
    publish(hooks::chart_closed{-1});
    publish(hooks::journey_chosen{0, 4, 3});
    publish(hooks::departed{0, 4});
    publish(hooks::time_passed{100, 148});
    publish(hooks::meeting{3, 2, false});
    publish(hooks::drive_exit{4});
    publish(hooks::arrived{4, 1, true});
    publish(hooks::dock_approach{4, "sys.second", "dock"});
    publish(hooks::docked{4, "sys.second", "dock"});
    publish(hooks::undocked{4, "sys.bay", ""});
    publish(hooks::craft_launched{2, 7});
    publish(hooks::craft_recalled{2, 7});
    publish(hooks::flight_mark{3, "sys.second", "Open", "gate", "held"});
    publish(hooks::flight_frame{30, 4, true});
    publish(hooks::timer_ended{"m", "gate"});
    publish(hooks::cockpit_opened{4, true});
    publish(hooks::ship_destroyed{3});
    publish(hooks::ship_lost{});
    publish(hooks::ship_hit{"ram", 40, "hull", {"drive", "guns"}});
    publish(hooks::enemy_destroyed{3, 0x102, 9});
    publish(hooks::talk_left{4, "s"});
    publish(hooks::trade_opened{5});
    publish(hooks::trade_closed{5});
    publish(hooks::trade_refused{5, "ore", "none_left"});
    publish(hooks::mining_failed{6, "no_pods"});
    publish(hooks::hold_changed{"ore", -2, "trade"});
    publish(hooks::part_fitted{"engine", 1, "drive"});
    publish(hooks::part_removed{"engine", 2, "cell"});
    publish(hooks::standing_changed{3, 12, 10});
    publish(hooks::base_beaten{6, 3, true});
    publish(hooks::system_changed{6, "drowned", true, 0, 1});
    publish(hooks::scene3d_started{"arrival"});
    publish(hooks::scene3d_ended{"arrival", true});
    publish(hooks::scene3d_choice{"arrival", "hail", 2});
    publish(hooks::room_entered{"hall"});
    publish(hooks::room_clicked{"hall", "door"});
    publish(hooks::room_choice{"hall", "again", 1});
    publish(hooks::room_left{"hall"});
    publish(hooks::encounter_started{"ambush", 4});
    publish(hooks::encounter_ended{"ambush", 4, "won"});
    publish(hooks::call_hung_up{5, "dropped"});
    publish(hooks::call_missed{5, true});
    EXPECT_EQ(log_, (std::vector<std::string>{
                        "m: game_started\tcluster=2",
                        "m: game_loaded\t",
                        "m: before_save\t",
                        "m: leg_flown\ttime=40",
                        "m: system_reached\tsystem=7",
                        "m: before_encounter\tcancelled=false level=2 species=3",
                        "m: talk_opened\tcluster=1 graph=g species=4 species_name=A system=6 "
                        "system_name=B time=90",
                        "m: talk_said\tgraph=g node=2 species=4 state=s text=words words=x,3",
                        "m: talk_chose\tgraph=g option=1 species=4 state=s text=yes text_id=8",
                        "m: talk_action\targ=5 name=give",
                        "m: talk_closed\tgraph= species=4",
                        "m: fight_started\tlevel=1 species=3",
                        "m: fight_ended\tlevel=1 outcome=won species=3 won=true",
                        "m: trade_completed\tgiven=1,2 received=9 species=5",
                        "m: trade_button\taction=raise species=4",
                        "m: deposit_mined\tsystem=6 type=4",
                        "m: screen_opened\tname=chart resumed=false",
                        "m: screen_closed\tname=cockpit resumed=true",
                        "m: game_saved\tcheckpoint=cockpit",
                        "m: before_ending\tcancelled=false outcome=haven",
                        "m: ending_reached\toutcome=haven",
                        "m: chart_opened\tsystem=3",
                        "m: chart_closed\tsystem=-1",
                        "m: journey_chosen\tfrom=0 legs=3 to=4",
                        "m: departed\tfrom=0 to=4",
                        "m: time_passed\tfrom=100 to=148",
                        "m: meeting\tattacks=false level=2 species=3",
                        "m: drive_exit\treplaceable=false system=4",
                        "m: arrived\thome=true replaceable=false species=1 system=4",
                        "m: dock_approach\tbody=sys.second port=dock system=4",
                        "m: docked\tbody=sys.second port=dock system=4",
                        "m: undocked\tbody=sys.bay port= system=4",
                        "m: craft_launched\tindex=7 launch_type=2",
                        "m: craft_recalled\tindex=7 launch_type=2",
                        "m: flight_mark\tbody=sys.second clip=Open index=3 mark=held move=gate",
                        "m: flight_frame\tfight=true frame=30 system=4",
                        "m: timer_ended\tmod=m name=gate",
                        "m: cockpit_opened\tquiet=true system=4",
                        "m: ship_destroyed\tspecies=3",
                        "m: ship_lost\t",
                        "m: ship_hit\tamount=40 broken=drive,guns result=hull weapon=ram",
                        "m: enemy_destroyed\tindex=9 model=258 species=3",
                        "m: talk_left\tgraph= species=4 state=s",
                        "m: trade_opened\tspecies=5",
                        "m: trade_closed\tspecies=5",
                        "m: trade_refused\titem=ore species=5 why=none_left",
                        "m: mining_failed\tresult=no_pods system=6",
                        "m: hold_changed\tdelta=-2 item=ore why=trade",
                        "m: part_fitted\tbay=engine part=drive socket=1",
                        "m: part_removed\tbay=engine part=cell socket=2",
                        "m: standing_changed\tnew=10 old=12 species=3",
                        "m: base_beaten\tspared=true species=3 system=6",
                        "m: system_changed\tdeclared=true field=drowned new=1 old=0 system=6",
                        "m: scene3d_started\tname=arrival",
                        "m: scene3d_ended\tname=arrival skipped=true",
                        "m: scene3d_choice\tanswer=2 choice=hail scene=arrival",
                        "m: room_entered\tname=hall",
                        "m: room_clicked\tobject=door room=hall",
                        "m: room_choice\tanswer=1 choice=again room=hall",
                        "m: room_left\tname=hall",
                        "m: encounter_started\tname=ambush system=4",
                        "m: encounter_ended\tname=ambush outcome=won system=4",
                        "m: call_hung_up\thow=dropped species=5",
                        "m: call_missed\tspecies=5 story=true",
                    }));
    // (Every event the scripts hear was told, with every field its description names.)
    std::set<std::string> told;
    for (const auto& line : log_)
        told.insert(line.substr(3, line.find('\t') - 3));
    EXPECT_EQ(told.size(), starspeed::games::script::event_shapes().size());
    for (const auto& shape : starspeed::games::script::event_shapes()) {
        EXPECT_TRUE(told.contains(std::string(shape.name))) << shape.name;
        for (const auto field : shape.fields) {
            const auto line = std::ranges::find_if(log_, [&](const std::string& l) {
                return l.starts_with("m: " + std::string(shape.name) + "\t");
            });
            ASSERT_NE(line, log_.end());
            EXPECT_NE(line->find(std::string(field) + "="), std::string::npos)
                << shape.name << " " << field;
        }
    }
}

TEST_F(lua_mods, tell_their_own_events_after_the_handlers_of_the_event_told_breadth_first) {
    file("a", "main.lua", R"(
        local ss = starspeed
        ss.on("game_loaded", function()
            ss.emit("x", {n = 1, words = {"one", "two"}})
            print("a emitted")
            ss.emit("y")
        end)
        ss.on("named:z", function(e) print("a heard z", e.from) end))");
    file("b", "main.lua", R"(
        local ss = starspeed
        ss.on("game_loaded", function() print("b heard game_loaded") end)
        ss.on("named:x", function(e)
            print("b heard x", e.n, e.words[2])
            e.n = 5 -- (its own copy)
            ss.emit("z", {from = "b"})
        end)
        ss.on("named:x", function(e) print("b heard x again", e.n) end)
        ss.on("named:y", function(e) print("b heard y", next(e)) end))");
    auto a = found("a"), b = found("b");
    a.manifest.experimental = b.manifest.experimental = true;
    ASSERT_TRUE(load({a, b}));
    publish(hooks::game_loaded{});
    EXPECT_EQ(log_, (std::vector<std::string>{"a: a emitted", "b: b heard game_loaded",
                                              "b: b heard x\t1\ttwo", "b: b heard x again\t1",
                                              "b: b heard y\tnil", "a: a heard z\tb"}));
    // An event no one hears is not queued; nothing is left.
    log_.clear();
    loader_->requests()->end_tick();
    EXPECT_TRUE(log_.empty());
}

TEST_F(lua_mods, emit_nothing_while_they_load_and_only_what_a_store_keeps) {
    EXPECT_FALSE(load_one("starspeed.emit('x')"));
    EXPECT_FALSE(load_one("starspeed.on('named:', print)"));
    ASSERT_TRUE(load_experimental(R"(
        local ss = starspeed
        ss.on("named:x", function() print("x") end)
        ss.on("game_loaded", function()
            print(pcall(ss.emit, "x", {f = print}))
            print(pcall(ss.emit, ""))
        end))"));
    log_.clear();
    publish(hooks::game_loaded{});
    ASSERT_EQ(log_.size(), 2u);
    EXPECT_TRUE(log_[0].starts_with("m: false")) << log_[0];
    EXPECT_TRUE(log_[1].starts_with("m: false")) << log_[1];
}

TEST_F(lua_mods, copy_what_they_emit_with_no_count_of_its_values_or_its_text) {
    ASSERT_TRUE(load_experimental(R"(
        local ss = starspeed
        ss.on("named:big", function(e) print(#e.values, e.values[250000], #e.bytes, e.bytes:byte(2)) end)
        ss.on("game_loaded", function()
            local values = {}
            for i = 1, 250000 do values[i] = i end
            ss.emit("big", {values = values, bytes = "a\255" .. string.rep("x", 9 * 1024 * 1024)})
        end))"));
    publish(hooks::game_loaded{});
    EXPECT_EQ(log_, std::vector<std::string>{"m: 250000\t250000\t9437186\t255"});
}

TEST_F(lua_mods, drop_what_they_emit_past_the_ceiling_of_copies_in_a_tick) {
    ASSERT_TRUE(load_experimental(R"(
        local ss = starspeed
        heard = 0
        for i = 1, 4 do ss.on("named:big", function(e) heard = heard + 1 end) end
        ss.on("game_loaded", function()
            local big = {text = string.rep("x", 1024 * 1024)}
            for i = 1, 100 do ss.emit("big", big) end
        end)
        ss.on("leg_flown", function() print(heard) heard = 0 end))"));
    publish(hooks::game_loaded{});
    publish(hooks::leg_flown{1});
    // (A copy is the table and its string, 16 bytes each, and the string's length; four handlers
    // take four copies: 63 emits fit under 256 MiB.)
    ASSERT_EQ(log_.size(), 2u);
    EXPECT_NE(
        log_[0].find("more than 256 MiB of what is emitted was copied in one tick: 'named:big'"),
        std::string::npos)
        << log_[0];
    EXPECT_EQ(log_[1], "m: 252");
    EXPECT_TRUE(loader_->mod("m")->active());
    // The next tick counts afresh.
    loader_->requests()->end_tick();
    log_.clear();
    publish(hooks::game_loaded{});
    publish(hooks::leg_flown{1});
    EXPECT_EQ(log_.back(), "m: 252");
}

TEST_F(lua_mods, tell_a_script_with_no_room_for_a_copy_nothing_and_leave_it_on) {
    file("full", "main.lua", R"(
        local ss = starspeed
        -- (32 MiB of its 64 held: doubled, as a long string.rep counts as too many instructions.)
        local text = string.rep("y", 4 * 1024 * 1024)
        for i = 1, 3 do text = text .. text end
        kept = text
        ss.on("named:x", function(e) print("told", #e.text) end))");
    file("sender", "main.lua", R"(
        local ss = starspeed
        ss.on("game_loaded", function()
            local text = string.rep("z", 4 * 1024 * 1024)
            for i = 1, 3 do text = text .. text end
            ss.emit("x", {text = text})
            ss.emit("x", {text = "small"})
        end))");
    auto full = found("full"), sender = found("sender");
    full.manifest.experimental = sender.manifest.experimental = true;
    ASSERT_TRUE(load({full, sender}));
    publish(hooks::game_loaded{});
    ASSERT_EQ(log_.size(), 2u);
    EXPECT_NE(log_[0].find("full: it has no room for what 'named:x' tells"), std::string::npos)
        << log_[0];
    EXPECT_EQ(log_[1], "full: told\t5");
    EXPECT_TRUE(loader_->mod("full")->active());
    EXPECT_TRUE(loader_->mod("sender")->active());
}

TEST_F(lua_mods, draw_no_random_number_in_any_handler_while_a_fight_is_on) {
    bool fighting = true;
    ASSERT_TRUE(load_experimental(R"(
        local ss = starspeed
        ss.on("screen_opened", function(e)
            print(e.name, pcall(ss.random, 6) and "drew" or "refused")
            ss.emit("after")
        end)
        ss.on("named:after", function() print("after", pcall(ss.random15) and "drew" or "refused") end)
        ss.on("fight_ended", function() print("ended", pcall(ss.random, 6) and "drew" or "refused") end))"));
    loader_->requests()->set_fight_probe([&] { return fighting; });
    const auto before = stream_.state();
    publish(hooks::screen_opened{"pause_menu", false});
    EXPECT_EQ(stream_.state(), before);
    fighting = false;
    publish(hooks::fight_ended{3, 2, true, "won"});
    publish(hooks::screen_opened{"chart", false});
    EXPECT_EQ(log_,
              (std::vector<std::string>{"m: pause_menu\trefused", "m: after\trefused",
                                        "m: ended\tdrew", "m: chart\tdrew", "m: after\tdrew"}));
    loader_->requests()->set_fight_probe(nullptr);
}

TEST_F(lua_mods, drop_their_own_events_past_the_ceiling_of_a_tick) {
    ASSERT_TRUE(load_experimental(R"(
        local ss = starspeed
        heard = 0
        ss.on("named:loop", function() heard = heard + 1 ss.emit("loop") end)
        ss.on("named:many", function() heard = heard + 1 end)
        ss.on("game_loaded", function() ss.emit("loop") end)
        ss.on("before_save", function() for i = 1, 20000 do ss.emit("many") end end)
        ss.on("leg_flown", function() print(heard) heard = 0 end))"));
    publish(hooks::game_loaded{});
    publish(hooks::leg_flown{1});
    ASSERT_EQ(log_.size(), 2u);
    EXPECT_NE(log_[0].find("more than 10000 events were queued in one tick: 'named:loop'"),
              std::string::npos)
        << log_[0];
    EXPECT_EQ(log_[1], "m: 10000");
    EXPECT_TRUE(loader_->mod("m")->active());
    // The next tick counts again: what a loop of emits in one handler queues is cut at the ceiling
    // too.
    loader_->requests()->end_tick();
    log_.clear();
    publish(hooks::before_save{});
    publish(hooks::leg_flown{1});
    ASSERT_EQ(log_.size(), 2u);
    EXPECT_NE(log_[0].find("'named:many'"), std::string::npos) << log_[0];
    EXPECT_EQ(log_[1], "m: 10000");
    loader_->requests()->end_tick();
    log_.clear();
    publish(hooks::before_save{});
    publish(hooks::leg_flown{1});
    EXPECT_EQ(log_.back(), "m: 10000");
}

TEST_F(lua_mods, draw_no_random_number_in_what_is_told_while_a_fight_runs) {
    ASSERT_TRUE(load_experimental(R"(
        local ss = starspeed
        ss.on("fight_started", function(e)
            print("started", pcall(ss.random, 6))
            print("started", pcall(ss.random15))
            ss.vars.set("seen", e.species)
            ss.emit("in_fight")
        end)
        ss.on("named:in_fight", function()
            print("emitted", pcall(ss.random, 6))
            ss.emit("still")
        end)
        ss.on("named:still", function() print("still", pcall(ss.random, 6)) end)
        ss.on("fight_ended", function(e) print("ended", e.outcome, (pcall(ss.random, 6))) ss.emit("after") end)
        ss.on("named:after", function() print("after", (pcall(ss.random, 6))) end))"));
    const auto before = stream_.state();
    publish(hooks::fight_started{3, 2});
    EXPECT_EQ(stream_.state(), before) << "nothing was drawn from the fight's stream";
    EXPECT_EQ(vars_.at("mod.m.seen"), 3) << "the variables may be written";
    ASSERT_EQ(log_.size(), 4u);
    for (const auto& line : log_) {
        EXPECT_NE(line.find("false"), std::string::npos) << line;
        EXPECT_NE(
            line.find("no random number is drawn in a handler of what is told while a fight is on"),
            std::string::npos)
            << line;
    }
    EXPECT_TRUE(loader_->mod("m")->active());
    // As the fight ends, numbers may be drawn again.
    log_.clear();
    publish(hooks::fight_ended{3, 2, false, "paid"});
    EXPECT_EQ(log_, (std::vector<std::string>{"m: ended\tpaid\ttrue", "m: after\ttrue"}));
    EXPECT_NE(stream_.state(), before);
}

TEST_F(lua_mods, draw_no_random_number_at_a_meeting_whose_fleet_has_decided_to_attack) {
    ASSERT_TRUE(load_experimental(R"(
        local ss = starspeed
        ss.on("meeting", function(e)
            print(e.species, e.level, e.attacks, (pcall(ss.random, 6)))
        end))"));
    const auto before = stream_.state();
    publish(hooks::meeting{3, 2, true});
    EXPECT_EQ(stream_.state(), before) << "an attack decided is a fight";
    publish(hooks::meeting{4, 3, false});
    EXPECT_EQ(log_, (std::vector<std::string>{"m: 3\t2\ttrue\tfalse", "m: 4\t3\tfalse\ttrue"}));
    EXPECT_NE(stream_.state(), before);
}

TEST_F(lua_mods, queue_what_they_ask_for_in_the_order_asked) {
    auto cues = starspeed::audio::cue_map::parse(
        R"({"cues": {"effect.ui.confirm": {"sources": [{"driver": "any", "effect": 3}]}}})");
    ASSERT_TRUE(cues) << cues.error().message;
    data_.cues = std::move(*cues);
    ASSERT_TRUE(load_experimental(R"(
        local ss = starspeed
        ss.on("game_loaded", function()
            ss.screen.open("trade", {species = 3, table = "salvage", system = 4})
            ss.sound("effect.ui.confirm")
            ss.talk.open(5)
            ss.music("stop")
            ss.flow.raise("probe")
            ss.sound("effect.none")
            ss.sound("effect.none")
            print(pcall(ss.screen.open, "trade", {species = 1.5}))
            print(pcall(ss.screen.open, "trade", {[1] = 2}))
            print(pcall(ss.screen.open, ""))
            ss.talk.open("ferrykeeper")
            print(pcall(ss.talk.open, ""))
        end))"));
    publish(hooks::game_loaded{});
    const auto& requests = *loader_->requests();
    using kind = hooks::script_request::kind;
    ASSERT_EQ(requests.openings().size(), 4u);
    EXPECT_EQ(requests.openings()[3].what, kind::talk);
    EXPECT_EQ(requests.openings()[3].name, "ferrykeeper");
    const auto& screen = requests.openings()[0];
    EXPECT_EQ(screen.what, kind::screen);
    EXPECT_EQ(screen.name, "trade");
    EXPECT_EQ(screen.numbers, (std::map<std::string, int, std::less<>>{{"species", 3}}));
    EXPECT_EQ(screen.texts,
              (std::map<std::string, std::string, std::less<>>{{"table", "salvage"}}));
    EXPECT_EQ(screen.system, 4);
    EXPECT_EQ(screen.mod, "m");
    EXPECT_EQ(requests.openings()[1].what, kind::talk);
    EXPECT_EQ(requests.openings()[1].species, 5);
    EXPECT_EQ(requests.openings()[2].what, kind::flow);
    EXPECT_EQ(requests.openings()[2].name, "probe");
    const auto played = loader_->requests()->take_presentation();
    ASSERT_EQ(played.size(), 2u);
    EXPECT_EQ(played[0].what, kind::sound);
    EXPECT_EQ(played[0].name, "effect.ui.confirm");
    EXPECT_EQ(played[1].what, kind::music);
    EXPECT_EQ(played[1].name, "stop");
    // (A sound the game does not have is told of once and not played; what cannot be asked is
    // refused.)
    ASSERT_EQ(log_.size(), 5u);
    EXPECT_NE(log_[0].find("no sound called 'effect.none'"), std::string::npos) << log_[0];
    for (std::size_t i = 1; i < log_.size(); ++i)
        EXPECT_TRUE(log_[i].starts_with("m: false")) << log_[i];
    EXPECT_TRUE(loader_->mod("m")->active());
    // Nothing is asked for while a mod loads.
    EXPECT_FALSE(load_one("starspeed.talk.open(3)"));
    EXPECT_FALSE(load_one("starspeed.sound('effect.ui.confirm')"));
}

namespace {

/// The first block of Lua code in `page` (of the source tree) that follows `after`.
std::string lua_block_of(const std::string& page, const std::string& after) {
    std::ifstream in(fs::path(STARSPEED_SOURCE_DIR) / page, std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    const auto from = text.find("```lua\n", text.find(after));
    const auto to = text.find("```", from + 7);
    return from == std::string::npos || to == std::string::npos
               ? std::string()
               : text.substr(from + 7, to - from - 7);
}

} // namespace

TEST_F(lua_mods, play_a_screens_music_from_the_screen_opened_and_closed_events) {
    // The recipe of experimental/sound.md as written, told the events a pack's screens tell, in the
    // order they tell them (the chart, the page of a system over it, the trading page over that and
    // back, a talk and back, the page left): example_pack_test plays the same through the game.
    auto cues = starspeed::audio::cue_map::parse(R"({"cues": {
        "music.travel": {"sources": [{"recording": "audio/travel.ogg", "loop": true}]},
        "music.business": {"sources": [{"recording": "audio/business.ogg", "loop": true}]}}})");
    ASSERT_TRUE(cues) << cues.error().message;
    data_.cues = std::move(*cues);
    const auto recipe = lua_block_of("docs/modding/experimental/sound.md", "## Music for a screen");
    ASSERT_FALSE(recipe.empty());
    ASSERT_TRUE(load_experimental(recipe));
    using kind = hooks::script_request::kind;
    const auto played = [&] {
        std::vector<std::string> names;
        for (const auto& asked : loader_->requests()->take_presentation()) {
            EXPECT_EQ(asked.what, kind::music);
            names.push_back(asked.name);
        }
        return names;
    };
    using names = std::vector<std::string>;
    publish(hooks::screen_opened{"main_menu", false});
    EXPECT_TRUE(played().empty());
    publish(hooks::screen_opened{"chart", false});
    EXPECT_EQ(played(), names{"music.travel"});
    publish(hooks::screen_opened{"system_view", false});
    EXPECT_EQ(played(), names{"music.business"});
    publish(hooks::screen_opened{"trade", false});
    publish(hooks::screen_closed{"trade", false});
    EXPECT_TRUE(played().empty());
    publish(hooks::screen_opened{"talk", false});
    EXPECT_TRUE(played().empty());
    publish(hooks::screen_closed{"talk", false});
    EXPECT_EQ(played(), names{"music.business"});
    publish(hooks::screen_closed{"system_view", false});
    EXPECT_EQ(played(), names{"music.travel"});
    // A load: only the screen it resumes at is told, and its tune is asked for again.
    publish(hooks::game_loaded{});
    publish(hooks::screen_opened{"system_view", true});
    EXPECT_EQ(played(), names{"music.business"});
    EXPECT_TRUE(log_.empty()) << log_.front();
}

TEST_F(lua_mods, call_off_what_can_be_called_off) {
    const auto loaded =
        load_one("starspeed.on('before_encounter', function(e) e.cancelled = e.species == 3 end)");
    ASSERT_TRUE(loaded) << loaded.error().message;
    EXPECT_FALSE(publish(hooks::before_encounter{3, 2}));
    EXPECT_TRUE(publish(hooks::before_encounter{4, 2}));
}

TEST_F(lua_mods, are_switched_off_by_an_error_in_play) {
    const auto loaded = load_one(R"(
        starspeed.on("before_encounter", function(e) e.cancelled = true error("lost") end)
        starspeed.on("leg_flown", function() print("still called") end))");
    ASSERT_TRUE(loaded) << loaded.error().message;
    EXPECT_TRUE(publish(hooks::before_encounter{3, 2})) << "a handler that fails calls nothing off";
    publish(hooks::leg_flown{1});
    publish(hooks::before_encounter{3, 2});
    ASSERT_EQ(log_.size(), 1u);
    EXPECT_NE(log_[0].find("switched off: m/main.lua:2: lost"), std::string::npos) << log_[0];
    EXPECT_FALSE(loader_->mod("m")->active());
    EXPECT_EQ(lua_gettop(loader_->mod("m")->state()), 0);
}

TEST_F(lua_mods, register_only_while_they_load_and_only_what_there_is) {
    const auto unknown = load_one("starspeed.on('screen_painted', function() end)");
    ASSERT_FALSE(unknown);
    EXPECT_NE(unknown.error().message.find("no event 'screen_painted'"), std::string::npos)
        << unknown.error().message;

    const auto loaded =
        load_one("starspeed.on('game_loaded', function() starspeed.on('leg_flown', print) end)");
    ASSERT_TRUE(loaded) << loaded.error().message;
    log_.clear();
    publish(hooks::game_loaded{});
    ASSERT_EQ(log_.size(), 1u);
    EXPECT_NE(log_[0].find("main chunk"), std::string::npos) << log_[0];
}

TEST_F(lua_mods, hear_nothing_when_their_loading_failed) {
    const auto loaded =
        load_one("starspeed.on('leg_flown', function() print('heard') end) error('no')");
    ASSERT_FALSE(loaded);
    log_.clear();
    publish(hooks::leg_flown{1});
    EXPECT_TRUE(log_.empty());
}

TEST_F(lua_mods, keep_a_store_with_a_saved_game) {
    const auto loaded = load_one(R"(
        local ss = starspeed
        local store = ss.store
        store.runs = 0
        ss.on("leg_flown", function(e)
            store.runs = store.runs + 1
            store.legs = store.legs or {}
            store.legs[#store.legs + 1] = e.time
        end)
        ss.on("game_loaded", function()
            local keys = {}
            for k, v in ss.sorted_pairs(store.odd) do keys[#keys + 1] = math.type(k) or type(k) end
            print(store == ss.store, store.runs, table.concat(store.legs, ","), table.concat(keys, " "),
                  store.odd[7], store.odd["7"], store.odd["#7"], math.type(store.odd.whole), store.odd.whole,
                  math.type(store.odd.big), store.odd.yes, next(store.odd.none))
        end)
        ss.on("talk_closed", function()
            store.odd = {[7] = "seven", ["7"] = "text", ["#7"] = "marked", whole = 2.0, big = math.mininteger,
                         yes = false, none = {}}
        end))");
    ASSERT_TRUE(loaded) << loaded.error().message;
    publish(hooks::leg_flown{30});
    publish(hooks::leg_flown{12});
    publish(hooks::talk_closed{});
    const auto saved = loader_->collect();
    EXPECT_EQ(saved.dump(),
              R"({"m":{"store":{"legs":[30,12],"odd":{"##7":"marked","#7":"seven","7":"text",)"
              R"("big":-9223372036854775808,"none":{},"whole":2.0,"yes":false},"runs":2},)"
              R"("version":"0.0.0"}})");

    // A new game has the store the mod loaded with.
    loader_->new_game();
    EXPECT_EQ(loader_->collect().dump(), R"({"m":{"store":{"runs":0},"version":"0.0.0"}})");
    publish(hooks::leg_flown{1});
    // (Through text, as a saved game goes.)
    auto doc = nlohmann::json::parse(saved.dump());
    doc["gone"] = {{"version", "2.0.0"}, {"store", {{"kept", 1}}}};
    const auto others = loader_->restore(doc);
    EXPECT_EQ(others.dump(), R"({"gone":{"store":{"kept":1},"version":"2.0.0"}})");
    publish(hooks::game_loaded{});
    ASSERT_FALSE(log_.empty());
    EXPECT_EQ(
        log_.back(),
        "m: true\t2\t30,12\tinteger string string string string string string\tseven\ttext\tmarked"
        "\tfloat\t2.0\tinteger\tfalse\tnil");
    EXPECT_EQ(loader_->collect().dump(), saved.dump());
    // A saved game that has nothing for the mod gives it the store it loaded with.
    loader_->restore(nlohmann::json::object());
    EXPECT_EQ(loader_->collect().dump(), R"({"m":{"store":{"runs":0},"version":"0.0.0"}})");
}

TEST_F(lua_mods, save_nothing_for_an_empty_store) {
    const auto loaded = load_one("");
    ASSERT_TRUE(loaded) << loaded.error().message;
    EXPECT_TRUE(loader_->collect().empty());
    EXPECT_EQ(stream_.state(), 5u);
}

// A thread of a mod's (a scene's, which waits) calls the game's functions as its handlers do, and
// is dropped as a game is begun or loaded.
TEST_F(lua_mods, run_threads_with_the_games_functions_and_drop_them_with_the_game) {
    const auto loaded = load_one(R"(
        local ss = starspeed
        ss.store.seen = 0
        function scene(n)
            ss.vars.set("count", n)
            ss.store.seen = ss.store.seen + 1
            local more = ss.wait(ss.vars.get("mod.m.count"))
            ss.vars.add("count", more)
            return ss.vars.get("mod.m.count")
        end)");
    ASSERT_TRUE(loaded) << loaded.error().message;
    starspeed::script::lua_mod& mod = *loader_->mod("m");
    mod.define("wait",
               [](lua_State* l) { return starspeed::script::lua_mod::yield(l, lua_gettop(l)); });
    std::vector<starspeed::script::thread_end> ends;
    loader_->runtime().on_thread_end(
        [&](const starspeed::script::lua_mod&, starspeed::script::thread_id,
            starspeed::script::thread_end why) { ends.push_back(why); });
    const auto start = [&] {
        lua_getglobal(mod.state(), "scene");
        lua_pushinteger(mod.state(), 4);
        return mod.start_thread(1).value_or(0);
    };
    const auto resume = [&](starspeed::script::thread_id id, lua_Integer given) {
        lua_pushinteger(mod.state(), given);
        const auto came = mod.resume(id, 1);
        EXPECT_TRUE(came) << (came ? "" : came.error().message);
        const lua_Integer value = came && came->values == 1 ? lua_tointeger(mod.state(), -1) : -1;
        if (came)
            lua_pop(mod.state(), came->values);
        return value;
    };

    const auto id = start();
    EXPECT_EQ(resume(id, 0), 4);
    EXPECT_EQ(vars_.at("mod.m.count"), 4);
    EXPECT_EQ(resume(id, 3), 7);
    EXPECT_EQ(vars_.at("mod.m.count"), 7);
    EXPECT_EQ(loader_->collect().dump(), R"({"m":{"store":{"seen":1},"version":"0.0.0"}})");

    // A new game, and a loaded one, have none of the threads of the game left.
    const auto waiting = start();
    EXPECT_EQ(resume(waiting, 0), 4);
    loader_->new_game();
    EXPECT_EQ(mod.thread_state(waiting), starspeed::script::thread_status::none);
    const auto loaded_over = start();
    EXPECT_EQ(resume(loaded_over, 0), 4);
    loader_->restore(nlohmann::json::object());
    EXPECT_EQ(mod.thread_state(loaded_over), starspeed::script::thread_status::none);
    EXPECT_EQ(ends,
              (std::vector<starspeed::script::thread_end>{starspeed::script::thread_end::finished,
                                                          starspeed::script::thread_end::dropped,
                                                          starspeed::script::thread_end::dropped}));
    EXPECT_TRUE(mod.active());
    EXPECT_EQ(lua_gettop(mod.state()), 0);
}

TEST_F(lua_mods, are_switched_off_by_a_store_that_cannot_be_saved) {
    for (const std::string bad :
         {"ss.store.f = print", "ss.store.self = ss.store", "ss.store.n = 0/0",
          "ss.store.n = math.huge", "ss.store.s = '\\255'", "ss.store[1.5] = 1",
          "ss.store[true] = 1", "ss.store = 3",
          "local t = ss.store for i = 1, 100 do t.in_ = {} t = t.in_ end",
          "local t = {} for i = 1, 40 do t = {t, t} end ss.store.wide = t",
          "local s = string.rep('x', 1000000) for i = 1, 20 do ss.store[i] = s end"}) {
        SCOPED_TRACE(bad);
        log_.clear();
        modules_ = {};
        const auto loaded =
            load_one("local ss = starspeed ss.on('leg_flown', function() " + bad + " end) " +
                     "ss.on('talk_closed', function() print('still called') end)");
        ASSERT_TRUE(loaded) << loaded.error().message;
        publish(hooks::leg_flown{1});
        EXPECT_TRUE(loader_->mod("m")->active()) << (log_.empty() ? "" : log_.front());
        EXPECT_TRUE(loader_->collect().empty());
        EXPECT_FALSE(loader_->mod("m")->active());
        ASSERT_EQ(log_.size(), 2u);
        EXPECT_NE(log_[1].find("left out of this saved game"), std::string::npos) << log_[1];
        publish(hooks::talk_closed{});
        EXPECT_EQ(log_.size(), 2u);
        EXPECT_EQ(lua_gettop(loader_->mod("m")->state()), 0);
    }
}

TEST_F(lua_mods, hear_nothing_once_their_loader_is_gone) {
    ASSERT_TRUE(load_one("starspeed.on('leg_flown', function() print('heard') end)"));
    modules_ = {};
    loader_.reset();
    publish(hooks::leg_flown{1});
    EXPECT_TRUE(log_.empty());
}

TEST_F(lua_mods, keep_the_store_of_a_mod_switched_off_for_another_reason) {
    const auto loaded =
        load_one("starspeed.on('leg_flown', function() starspeed.store.n = 1 error('lost') end)");
    ASSERT_TRUE(loaded) << loaded.error().message;
    publish(hooks::leg_flown{1});
    EXPECT_FALSE(loader_->mod("m")->active());
    EXPECT_EQ(loader_->collect().dump(), R"({"m":{"store":{"n":1},"version":"0.0.0"}})");
}

TEST_F(lua_mods, add_actions_for_the_players_keys) {
    namespace ui = starspeed::games::ui;
    const std::size_t own = ui::binding_table().size();
    const auto loaded = load_one(R"(
        local ss = starspeed
        ss.register_action("mod.m.journal", {"key:j", "pad:north"}, "chart")
        ss.register_action("mod.m.shout", {}, "fight"))");
    ASSERT_TRUE(loaded) << loaded.error().message;
    ASSERT_EQ(actions_.table().size(), own + 2);
    const auto& journal = actions_.table()[own];
    EXPECT_EQ(journal.action, "mod.m.journal");
    EXPECT_EQ(journal.where, 4);
    EXPECT_EQ(journal.what, "m: journal");
    EXPECT_EQ(actions_.table()[own + 1].where, 1);
    const auto defaults = actions_.defaults();
    EXPECT_EQ(defaults.codes("mod.m.journal"), (std::vector<std::string>{"key:j", "pad:north"}));
    EXPECT_EQ(defaults.codes("ui.up"), ui::default_bindings().codes("ui.up"));
    EXPECT_EQ(ui::binding_label("mod.m.journal"), "journal");
    // A code shared with an action of the same screens is a clash, as between the program's own.
    auto bound = defaults;
    bound.set("mod.m.journal", {"key:z"});
    EXPECT_EQ(ui::actions_sharing(bound, "mod.m.journal", actions_.table()),
              std::vector<std::string>{"chart.zoom_in"});
    EXPECT_EQ(ui::binding_conflicts(bound, actions_.table()).size(), 1u);
    // A key of the rooms' is used where the rooms' own are.
    modules_ = {};
    const auto in_rooms = load_one("starspeed.register_action('mod.m.bag', {'key:tab'}, 'room')");
    ASSERT_TRUE(in_rooms) << in_rooms.error().message;
    EXPECT_EQ(ui::actions_sharing(actions_.defaults(), "mod.m.bag", actions_.table()),
              std::vector<std::string>{"room.next"});
}

TEST_F(lua_mods, add_no_action_after_they_have_loaded) {
    const auto loaded = load_one(R"(
        local ss = starspeed
        ss.on("game_loaded", function() ss.register_action("mod.m.late", {}, "both") end))");
    ASSERT_TRUE(loaded) << loaded.error().message;
    const auto own = actions_.table().size();
    publish(hooks::game_loaded{});
    EXPECT_EQ(actions_.table().size(), own);
    ASSERT_EQ(log_.size(), 1u);
    EXPECT_NE(log_[0].find("main chunk"), std::string::npos) << log_[0];
}

TEST_F(lua_mods, are_refused_actions_that_are_not_theirs_to_add) {
    for (const auto& [call, why] : std::vector<std::pair<std::string, std::string>>{
             {"('journal', {}, 'chart')", "a mod's action is named 'mod.m....'"},
             {"('mod.other.journal', {}, 'chart')", "a mod's action is named"},
             {"('mod.m.', {}, 'chart')", "a mod's action is named"},
             {"('ui.up', {}, 'menus')", "a mod's action is named"},
             {"('mod.m.a', {}, 'trade')", "invalid option 'trade'"},
             {"('mod.m.a', {}, 'room', 'page')", "cannot open the page"},
             {"('mod.m.a', {'z'}, 'chart')", "not key:, pad: or mouse:"},
             {"('mod.m.a', {'key:'}, 'chart')", "not key:, pad: or mouse:"},
             {"('mod.m.a', {1}, 'chart')", "a code is a string"},
             {"('mod.m.a', 'key:z', 'chart')", "table expected"},
         }) {
        SCOPED_TRACE(call);
        modules_ = {};
        const auto loaded = load_one("starspeed.register_action" + call);
        ASSERT_FALSE(loaded);
        EXPECT_NE(loaded.error().message.find(why), std::string::npos) << loaded.error().message;
    }
    modules_ = {};
    const auto twice =
        load_one("for i = 1, 2 do starspeed.register_action('mod.m.a', {}, 'both') end");
    ASSERT_FALSE(twice);
    EXPECT_NE(twice.error().message.find("registered by m and by m"), std::string::npos)
        << twice.error().message;
}

TEST_F(lua_mods, are_told_of_the_games_items_by_the_numbers_that_events_give) {
    using starspeed::games::trade::item_table;
    starspeed::games::trade::item fuel, salt;
    fuel.id = "fuel", fuel.family = "ship", fuel.name = "Fuel";
    salt.id = "salt", salt.family = "cargo";
    auto table = item_table::make({fuel, salt});
    ASSERT_TRUE(table) << table.error().message;
    data_.items = std::make_shared<const item_table>(std::move(*table));
    const auto loaded = load_one(R"(
        for _, item in ipairs(starspeed.game.items) do print(item.number, item.id, item.name) end)");
    ASSERT_TRUE(loaded) << loaded.error().message;
    EXPECT_EQ(log_, (std::vector<std::string>{"m: 0\tfuel\tFuel", "m: 1\tsalt\t"}));
}

TEST_F(lua_mods, are_told_of_the_game) {
    const std::string tell = R"(
        local g = starspeed.game
        local names = {}
        for _, s in ipairs(g.species_list) do names[#names + 1] = s.number .. " " .. s.name end
        print(g.module, g.api, table.concat(g.clusters, ","), table.concat(names, ",")))";
    const auto loaded = load_one("starspeed.on('game_loaded', function()" + tell + " end)" + tell);
    ASSERT_TRUE(loaded) << loaded.error().message;
    // (Data read after the mods loaded is shown once the loader is told that all of it is in.)
    data_.clusters.emplace_back().number = 3;
    loader_->finish();
    publish(hooks::game_loaded{});
    EXPECT_EQ(log_, (std::vector<std::string>{"m: starspeed.some-game\t1\t1,2\t2 fel",
                                              "m: starspeed.some-game\t1\t1,2,3\t2 fel"}));
}

TEST_F(lua_mods, are_told_whether_a_game_is_in_hand) {
    playing_ = false;
    const auto loaded = load_one(R"(
        print(starspeed.game.playing())
        starspeed.on("game_loaded", function() print(starspeed.game.playing()) end))");
    ASSERT_TRUE(loaded) << loaded.error().message;
    playing_ = true;
    loader_->finish();
    publish(hooks::game_loaded{});
    EXPECT_EQ(log_, (std::vector<std::string>{"m: false", "m: true"}));
}

// The example in mods/examples, as a player would copy it.
TEST_F(lua_mods, may_not_follow_a_link_out_of_their_directory) {
    file("m", "main.lua", "print(pcall(require, 'away') == false, require('near'))");
    file("m", "inside/near.lua", "return 'near'");
    file("elsewhere", "secret.lua", "return 'secret'");
    std::error_code error;
    fs::create_symlink(root_ / "elsewhere" / "secret.lua", root_ / "m" / "away.lua", error);
    if (error)
        GTEST_SKIP() << "no links can be made here";
    fs::create_symlink(root_ / "m" / "inside" / "near.lua", root_ / "m" / "near.lua");
    const auto loaded = load({found("m")});
    ASSERT_TRUE(loaded) << loaded.error().message;
    EXPECT_EQ(log_, (std::vector<std::string>{"m: true\tnear"}));
}

// (The scripts the program carries are under `starspeed.`: a mod's own files of that name are
// not read in their place.)
TEST_F(lua_mods, require_the_scripts_the_program_carries_by_their_names) {
    file("m", "main.lua", R"(
        local arrival = require("starspeed.arrival")
        print(type(arrival), type(arrival.use), require("starspeed.arrival") == arrival)
        print(pcall(require, "starspeed.nothing") == false, require("starspeed_own")))");
    file("m", "starspeed/nothing.lua", "return 'own'");
    file("m", "starspeed_own.lua", "return 'own'");
    // (A mod's main script under starspeed/ is its own file.)
    file("n", "starspeed/arrival.lua", "print('the mod\\'s own')");
    const auto loaded = load({found("m"), found("n", "starspeed/arrival.lua")});
    ASSERT_TRUE(loaded) << loaded.error().message;
    EXPECT_EQ(log_, (std::vector<std::string>{"m: table\tfunction\ttrue", "m: true\town",
                                              "n: the mod's own"}));
}

TEST_F(lua_mods, hear_an_event_with_so_many_functions_and_add_so_many_actions) {
    const auto loaded = load_one(R"(
        local ss = starspeed
        for i = 1, 16 do ss.on("leg_flown", function() end) end
        ss.on("game_loaded", function() end)
        print(pcall(ss.on, "leg_flown", function() end))
        for i = 1, 32 do ss.register_action("mod.m.a" .. i, {}, "both") end
        print(pcall(ss.register_action, "mod.m.more", {}, "both")))");
    ASSERT_TRUE(loaded) << loaded.error().message;
    ASSERT_EQ(log_.size(), 2u);
    EXPECT_NE(log_[0].find("false"), std::string::npos);
    EXPECT_NE(log_[0].find("at most 16"), std::string::npos) << log_[0];
    EXPECT_NE(log_[1].find("at most 32"), std::string::npos) << log_[1];
    EXPECT_EQ(actions_.table().size(), starspeed::games::ui::binding_table().size() + 32);
}

TEST_F(lua_mods, are_switched_off_at_once_by_a_first_store_that_cannot_be_saved) {
    const auto loaded = load_one(R"(
        starspeed.store.f = print
        starspeed.on("leg_flown", function() print("still called") end))");
    ASSERT_TRUE(loaded) << loaded.error().message;
    ASSERT_EQ(log_.size(), 1u);
    EXPECT_NE(log_[0].find("switched off: its store cannot be saved"), std::string::npos)
        << log_[0];
    publish(hooks::leg_flown{});
    EXPECT_EQ(log_.size(), 1u);
}

TEST_F(lua_mods, say_whether_they_keep_anything_without_being_changed_by_the_question) {
    const auto loaded = load_one(R"(
        local ss = starspeed
        ss.on("leg_flown", function() ss.store.f = print end)
        ss.on("system_reached", function() print("still called") end))");
    ASSERT_TRUE(loaded) << loaded.error().message;
    EXPECT_FALSE(loader_->holds_state());
    publish(hooks::leg_flown{});
    EXPECT_TRUE(loader_->holds_state());
    publish(hooks::system_reached{});
    EXPECT_EQ(log_, (std::vector<std::string>{"m: still called"}));
}

TEST_F(lua_mods, load_a_damaged_record_of_a_saved_game_without_fault) {
    const auto loaded = load_one(R"(
        local ss = starspeed
        ss.store.kept = 1
        ss.on("game_loaded", function() print(type(ss.store), ss.store.kept) end))");
    ASSERT_TRUE(loaded) << loaded.error().message;
    std::string deep = "1";
    for (int i = 0; i < 500; ++i)
        deep = "[" + deep + "]";
    for (const std::string saved :
         {R"(null)", R"([1])", R"({"m":7})", R"({"m":{}})", R"({"m":{"store":7}})",
          R"({"m":{"store":null}})",
          R"({"m":{"store":{"#":1,"#x":2,"#01":3,"#99999999999999999999":4}}})",
          R"({"m":{"store":{"big":18446744073709551615}}})"}) {
        loader_->restore(nlohmann::json::parse(saved));
        publish(hooks::game_loaded{});
    }
    loader_->restore(nlohmann::json::parse(R"({"m":{"store":)" + deep + "}}"));
    publish(hooks::game_loaded{});
    EXPECT_EQ(log_.size(), 9u);
}

namespace common = starspeed::games::common;

/// Rules that say what they were asked and answer something plain; a meeting is served as the game
/// serves it.
struct plain_travel final : hooks::travel_rules {
    explicit plain_travel(std::vector<std::string>& asked) : asked(asked) {}
    int fuel_for(int length, int working_pairs) const override {
        asked.push_back("fuel " + std::to_string(length) + " " + std::to_string(working_pairs));
        return length * 2;
    }
    std::vector<int> legs(int distance) const override {
        asked.push_back("legs " + std::to_string(distance));
        return {distance, 1};
    }
    common::encounter roll_encounter(const common::encounter_world& w) override {
        asked.push_back("meet " + std::to_string(w.cluster) + " " + std::to_string(w.random()));
        common::encounter met{2, 2};
        if (w.forced && *w.forced != 0) {
            met = {*w.forced, 3};
            *w.forced = 0;
        }
        return met;
    }
    bool attacks(int, hooks::species_number species, const common::attack_rule&,
                 const hooks::standing_fn&, const hooks::random15_fn&) override {
        asked.push_back("attacks " + std::to_string(species));
        return false;
    }
    bool answers_hail(int, hooks::species_number species, bool attacks) const override {
        asked.push_back("hail " + std::to_string(species) + (attacks ? " attacks" : " peaceful"));
        return !attacks;
    }
    int meeting_seconds(int, hooks::species_number species, int seconds) const override {
        asked.push_back("seconds " + std::to_string(species) + " " + std::to_string(seconds));
        return seconds;
    }
    std::vector<std::string>& asked;
};

class lua_travel : public lua_mods {
protected:
    void SetUp() override {
        lua_mods::SetUp();
        services_.provide<hooks::travel_rules>("game", std::make_unique<plain_travel>(asked_));
        world_.cluster = 1;
        world_.random = [this] { return ++drawn_; };
        world_.systems = {{10, 20, 30, 2}};
        world_.lives = [](int) { return true; };
        world_.signed_treaty = [](int species) { return species == 2; };
        world_.forced = &forced_;
    }
    hooks::travel_rules& rules() { return *ext::service_ref<hooks::travel_rules>(services_); }
    common::encounter meet() { return rules().roll_encounter(world_); }
    bool switched_off() const {
        return std::any_of(log_.begin(), log_.end(), [](const std::string& line) {
            return line.find("switched off") != std::string::npos;
        });
    }

    std::vector<std::string> asked_;
    common::encounter_world world_;
    int drawn_ = 0;
    int forced_ = 2;
};

TEST_F(lua_travel, a_roll_is_told_each_systems_number_and_a_list_without_numbers_still_passes) {
    world_.systems = {{10, 20, 30, 2, 0}, {11, 20, 30, 2, 4}};
    const auto loaded = load_one(R"(
        starspeed.override("travel.roll_encounter", function(base, a)
            local last = a.systems[2]
            base({cluster = a.cluster, position = a.position, treaties = a.treaties,
                  forced = 0, met = a.met,
                  systems = {{x = 1, y = 2, z = 3, species = 2, lives = true}}})
            return {species = last.species, level = last.number - 2,
                    forced = a.systems[1].number}
        end)
    )");
    ASSERT_TRUE(loaded) << loaded.error().message;
    const auto met = meet();
    EXPECT_FALSE(switched_off()) << (log_.empty() ? std::string() : log_.back());
    EXPECT_EQ(met.species, 2);
    EXPECT_EQ(met.level, 2);
}

TEST_F(lua_travel, is_overridden_rule_by_rule_with_the_rules_underneath_at_hand) {
    const auto loaded = load_one(R"(
        local ss = starspeed
        ss.override("travel.fuel_for", function(base, a)
            return {fuel = base(a).fuel + a.working_pairs}
        end)
        ss.override("travel.fuel_for", function(base, a)
            a.length = a.length + 1
            return {fuel = base(a).fuel * 10}
        end)
        ss.override("travel.legs", function(base, a) return {legs = {a.distance, 2, 3}} end)
        ss.override("travel.attacks", function(base, a)
            return {attacks = not base(a).attacks and a.species == 2}
        end))");
    ASSERT_TRUE(loaded) << loaded.error().message;
    EXPECT_EQ(rules().fuel_for(4, 3), (5 * 2 + 3) * 10); // the later layer is over the earlier one
    EXPECT_EQ(rules().legs(7), (std::vector<int>{7, 2, 3}));
    EXPECT_TRUE(rules().attacks(1, 2, {}, {}, {}));
    EXPECT_EQ(asked_, (std::vector<std::string>{"fuel 5 3", "attacks 2"}));
    EXPECT_FALSE(switched_off());
}

TEST_F(lua_travel, tells_what_a_rule_emits_at_the_end_of_the_tick) {
    ASSERT_TRUE(load_experimental(R"(
        local ss = starspeed
        ss.on("named:x", function(e) print("x", e.species) end)
        ss.override("travel.attacks", function(base, a)
            ss.emit("x", {species = a.species})
            print("overridden")
            return base(a)
        end))"));
    EXPECT_FALSE(rules().attacks(1, 2, {}, {}, {}));
    EXPECT_EQ(log_, std::vector<std::string>{"m: overridden"}) << "not told inside the rule";
    loader_->requests()->end_tick();
    EXPECT_EQ(log_, (std::vector<std::string>{"m: overridden", "m: x\t2"}));
}

// The effect contract of a rule that does things: the meeting served, the numbers drawn.
TEST_F(lua_travel, replaces_a_meeting_without_asking_underneath) {
    ASSERT_TRUE(load_one(R"(starspeed.override("travel.roll_encounter", function(base, w)
        assert(w.cluster == 1 and w.forced == 2 and w.treaties[1] == 2 and #w.treaties == 1)
        assert(w.systems[1].y == 20 and w.systems[1].species == 2 and w.systems[1].lives)
        return {species = -1, level = 3, forced = w.forced}
    end))"));
    EXPECT_EQ(meet().species, -1);
    EXPECT_EQ(forced_, 2);
    EXPECT_EQ(drawn_, 0);
    EXPECT_TRUE(asked_.empty());
    EXPECT_FALSE(switched_off()) << log_.front();
}

TEST_F(lua_travel, passes_a_meeting_through) {
    ASSERT_TRUE(load_one(
        "starspeed.override('travel.roll_encounter', function(base, w) return base(w) end)"));
    const auto met = meet();
    EXPECT_EQ(met.species, 2);
    EXPECT_EQ(met.level, 3);
    EXPECT_EQ(forced_, 0);
    EXPECT_EQ(drawn_, 1);
    EXPECT_EQ(asked_.size(), 1u);
}

TEST_F(lua_travel, keeps_what_was_done_underneath_when_the_answer_is_changed) {
    ASSERT_TRUE(load_one(R"(starspeed.override("travel.roll_encounter", function(base, w)
        local met = base(w)
        met.species = -1
        return met
    end))"));
    EXPECT_EQ(meet().species, -1);
    EXPECT_EQ(forced_, 0); // the meeting stays served
    EXPECT_EQ(drawn_, 1);
    // A mod may send the species after the ship again.
    EXPECT_FALSE(switched_off());
}

TEST_F(lua_travel, takes_a_meeting_the_mod_sends_after_the_ship) {
    forced_ = 0;
    ASSERT_TRUE(load_one(R"(starspeed.override("travel.roll_encounter", function(base, w)
        local met = base(w)
        met.forced = 2
        return met
    end))"));
    meet();
    EXPECT_EQ(forced_, 2);
}

TEST_F(lua_travel, uses_the_answer_from_underneath_when_the_mod_fails_after_it_and_asks_once) {
    ASSERT_TRUE(load_one(R"(starspeed.override("travel.roll_encounter", function(base, w)
        base(w)
        base(w) -- a second time is an error
    end))"));
    const auto met = meet();
    EXPECT_EQ(met.species, 2);
    EXPECT_EQ(forced_, 0);
    EXPECT_EQ(drawn_, 1);
    EXPECT_TRUE(switched_off());
    // Switched off, it passes every question on.
    meet();
    EXPECT_EQ(drawn_, 2);
    EXPECT_EQ(asked_.size(), 2u);
}

TEST_F(lua_travel, asks_underneath_once_for_a_mod_that_fails_before_it_does) {
    ASSERT_TRUE(
        load_one("starspeed.override('travel.roll_encounter', function() error('no') end)"));
    EXPECT_EQ(meet().species, 2);
    EXPECT_EQ(drawn_, 1);
    EXPECT_TRUE(switched_off());
}

// A call into a mod made from inside another of the same mod (here a rule it overrides twice) is
// refused memory past the mod's limit; that error is Lua's, and goes back through the program to
// the mod.
TEST_F(lua_travel, keeps_a_nested_calls_lack_of_memory_inside_the_mod) {
    ASSERT_TRUE(load_one(R"(
        local ss = starspeed
        ss.override("travel.fuel_for", function(base, a) return base(a) end)
        ss.override("travel.fuel_for", function(base, a)
            local held = {}
            for i = 1, 4096 do held[i] = false end
            local n, size = 0, 1 << 25
            while size >= 1 do
                local ok, more = pcall(function() return string.rep("x", size) .. n end)
                if ok then n = n + 1 held[n] = more else size = size // 2 end
            end
            local head
            pcall(function() while true do head = {head} end end)
            print("used KB", collectgarbage("count"), n)
            local ok, r = pcall(base, a)
            print("base", ok, ok and r.fuel or r)
            return ok and r or {fuel = 1}
        end))"));
    int fuel = 0;
    EXPECT_NO_THROW(fuel = rules().fuel_for(3, 1));
    // What is underneath ran, once, and its answer is had, whatever the mod then ran out of.
    EXPECT_EQ(fuel, 6);
    EXPECT_EQ(asked_, std::vector<std::string>{"fuel 3 1"});
}

// The hooks of a meeting on a journey: whether a fleet answers a hail, and how long the meeting
// lasts.
TEST_F(lua_travel, a_meeting_answers_a_hail_as_the_rules_say_until_a_mod_changes_it) {
    EXPECT_TRUE(rules().answers_hail(1, 2, false));
    EXPECT_FALSE(rules().answers_hail(1, 2, true));
    ASSERT_TRUE(load_one(R"(starspeed.override("travel.answers_hail", function(base, a)
        assert(a.cluster == 1 and type(a.attacks) == "boolean")
        if a.species == 3 then return {answers = true} end
        return {answers = not base(a).answers}
    end))"));
    EXPECT_FALSE(rules().answers_hail(1, 2, false)); // (base said yes, the mod turns it round)
    EXPECT_TRUE(rules().answers_hail(1, 2, true));
    EXPECT_TRUE(rules().answers_hail(1, 3, true)); // (answered without asking underneath)
    EXPECT_FALSE(switched_off());
}

TEST_F(lua_travel, a_meetings_seconds_are_the_clusters_until_a_mod_changes_them) {
    EXPECT_EQ(rules().meeting_seconds(1, 2, 10), 10);
    ASSERT_TRUE(load_one(R"(starspeed.override("travel.meeting_seconds", function(base, a)
        assert(a.cluster == 1 and a.seconds == 10)
        if a.species == 3 then return {seconds = 4} end
        return base(a)
    end))"));
    EXPECT_EQ(rules().meeting_seconds(1, 2, 10), 10);
    EXPECT_EQ(rules().meeting_seconds(1, 3, 10), 4);
    EXPECT_FALSE(switched_off());
}

TEST_F(lua_travel, a_meeting_of_no_seconds_or_over_ten_minutes_is_refused) {
    ASSERT_TRUE(load_one(
        "starspeed.override('travel.meeting_seconds', function() return {seconds = 0} end)"));
    EXPECT_EQ(rules().meeting_seconds(1, 2, 10), 10);
    EXPECT_TRUE(switched_off());
}

TEST_F(lua_travel, refuses_a_journey_of_no_stretches) {
    ASSERT_TRUE(load_one("starspeed.override('travel.legs', function() return {legs = {}} end)"));
    EXPECT_EQ(rules().legs(5), (std::vector<int>{5, 1}));
    EXPECT_TRUE(switched_off());
}

TEST_F(lua_travel, refuses_each_kind_of_bad_answer) {
    file("a", "main.lua", "starspeed.override('travel.fuel_for', function() return nil end)");
    file("b", "main.lua",
         "starspeed.override('travel.fuel_for', function() return {fuel = 1.5} end)");
    file("c", "main.lua",
         "starspeed.override('travel.fuel_for', function() return {fuel = -1} end)");
    file("d", "main.lua",
         "starspeed.override('travel.roll_encounter', function() return {species = 9, level = 3, "
         "forced = 0} end)");
    file("e", "main.lua",
         "starspeed.override('travel.attacks', function() return {attacks = 1} end)");
    const auto loaded = load({found("a"), found("b"), found("c"), found("d"), found("e")});
    ASSERT_TRUE(loaded) << loaded.error().message;
    EXPECT_EQ(rules().fuel_for(4, 3), 8);
    EXPECT_EQ(meet().species, 2);
    EXPECT_FALSE(rules().attacks(1, 2, {}, {}, {}));
    EXPECT_EQ(log_.size(), 5u);
    for (const auto& line : log_)
        EXPECT_NE(line.find("switched off: its override of travel."), std::string::npos) << line;
}

TEST_F(lua_travel, overrides_only_rules_there_are_and_only_while_loading) {
    const auto loaded = load_one("starspeed.override('travel.teleport', function() end)");
    ASSERT_FALSE(loaded);
    EXPECT_NE(loaded.error().message.find("no rule 'travel.teleport'"), std::string::npos)
        << loaded.error().message;
}

TEST_F(lua_travel, keeps_base_for_the_call_it_was_given_to) {
    ASSERT_TRUE(load_one(R"(
        local kept
        starspeed.override("travel.legs", function(base, a)
            if kept then print(pcall(kept, a)) end
            kept = base
            return base(a)
        end)
        starspeed.on("leg_flown", function() print(pcall(kept, {distance = 1})) end))"));
    rules().legs(5);
    publish(hooks::leg_flown{});
    ASSERT_EQ(log_.size(), 1u);
    EXPECT_NE(log_[0].find("base is for the call it was given to"), std::string::npos) << log_[0];
    EXPECT_EQ(asked_.size(), 1u);
}

/// A game that only puts pages up: what each was given to show is kept.
class paging_view final : public hooks::campaign_view {
public:
    explicit paging_view(std::deque<screens::page_source>& pages) : pages_(pages) {}
    std::function<std::unique_ptr<games_ui::screen>(screens::page_source)> page_maker() override {
        return [pages = &pages_](screens::page_source source) -> std::unique_ptr<games_ui::screen> {
            pages->push_back(std::move(source));
            return std::make_unique<blank_screen>();
        };
    }
    entt::registry& world() override { return world_; }
    hooks::variable_map& vars() override { return vars_; }
    int cluster() const override { return 1; }
    std::vector<entt::entity> systems() const override { return {}; }
    int live_worlds(hooks::species_number) const override { return 0; }
    bool treaty_with(hooks::species_number) const override { return false; }
    starspeed::games::combat::ship_systems& player_ship() override { return ship_; }
    starspeed::games::trade::holdings& cargo() override { return cargo_; }
    core::rng& random() override { return random_; }
    const starspeed::content::string_table& strings() const override { return strings_; }
    std::uint64_t ticks() const override { return 0; }
    int resource_goal() override { return 0; }
    hooks::species_number species_of(std::string_view) const override {
        return hooks::species_number{0};
    }
    const hooks::species_traits* traits(hooks::species_number) const override { return nullptr; }
    const hooks::game_data& data() const override { return data_; }

private:
    class blank_screen final : public games_ui::screen {
    public:
        std::string_view name() const override { return "blank"; }
        games_ui::screen_action update(games_ui::screen_context&) override { return {}; }
        void draw(games_ui::screen_context&) override {}
    };
    std::deque<screens::page_source>& pages_;
    entt::registry world_;
    hooks::variable_map vars_;
    starspeed::games::combat::ship_systems ship_;
    starspeed::games::trade::holdings cargo_;
    core::msc_lcg random_{1};
    starspeed::content::string_table strings_;
    hooks::game_data data_;
};

class no_lines final : public hooks::menu_lines {
public:
    std::vector<hooks::menu_line> below(hooks::campaign_view&, std::string_view) override {
        return {};
    }
};
class no_keys final : public hooks::page_keys {
public:
    std::unique_ptr<games_ui::screen> pressed(hooks::campaign_view&,
                                              const starspeed::input::input_state&) override {
        return nullptr;
    }
};

class lua_page : public lua_mods {
protected:
    void SetUp() override {
        lua_mods::SetUp();
        services_.provide<hooks::menu_lines>("game", std::make_unique<no_lines>());
        services_.provide<hooks::page_keys>("game", std::make_unique<no_keys>());
    }
    std::vector<hooks::menu_line> lines(const std::string& menu) {
        return ext::service_ref<hooks::menu_lines>(services_)->below(view_, menu);
    }
    /// Takes the `at`th line under the pause menu, and returns what the page it opens was given.
    screens::page_source& opened(std::size_t at = 0) {
        auto under = lines("pause_menu");
        under.at(at).choose();
        return pages_.back();
    }
    bool logged(const std::string& what) const {
        return std::any_of(log_.begin(), log_.end(), [&](const std::string& line) {
            return line.find(what) != std::string::npos;
        });
    }

    std::deque<screens::page_source> pages_;
    paging_view view_{pages_};
};

TEST_F(lua_page, is_opened_by_a_menu_line_and_shows_what_its_function_returns) {
    const auto loaded = load_one(R"(
        local ss = starspeed
        local count = 0
        ss.page("words", function(arg)
            count = count + 1
            assert(arg == nil)
            return {title = "Words " .. count, lines = {"plain", {text = "loud", bold = true, colour = "red"}, 7,
                    "caf\195\169\ttab"}}
        end)
        ss.page("mod.m.grid", function()
            return {kind = "table", columns = {{title = "A", width = 4}, {title = "B"}}, rows = {{1, {text = "two"}}, {}}}
        end)
        ss.page("spots", function()
            return {kind = "free", cells = {{row = 2, column = 3, text = "here", colour = "blue"}}}
        end)
        ss.menu_line("pause_menu", {label = "Words", opens = "words"})
        ss.menu_line("pause_menu", {label = "Grid", opens = "grid"})
        ss.menu_line("main_menu", {label = "Spots", opens = "spots"}))");
    ASSERT_TRUE(loaded) << loaded.error().message;
    const auto under = lines("pause_menu");
    ASSERT_EQ(under.size(), 2u);
    EXPECT_EQ(under[0].item.label, "Words");
    EXPECT_EQ(under[1].item.label, "Grid");
    ASSERT_EQ(lines("main_menu").size(), 1u);
    EXPECT_TRUE(lines("alien_menu").empty());

    EXPECT_EQ(under[0].choose().what, games_ui::screen_action::kind::push);
    ASSERT_EQ(pages_.size(), 1u);
    EXPECT_EQ(pages_[0].name, "mod.m.words");
    const auto words = pages_[0].show();
    ASSERT_TRUE(words);
    EXPECT_EQ(words->title, "Words 1");
    EXPECT_EQ(words->what, screens::page_content::kind::text);
    ASSERT_EQ(words->lines.size(), 4u);
    EXPECT_EQ(words->lines[0].text, "plain");
    EXPECT_FALSE(words->lines[0].bold);
    EXPECT_TRUE(words->lines[1].bold);
    EXPECT_EQ(words->lines[1].colour, screens::page_colour::red);
    EXPECT_EQ(words->lines[2].text, "7");
    EXPECT_EQ(words->lines[3].text, "caf? tab");
    EXPECT_EQ(pages_[0].show()->title, "Words 2") << "it is asked each time";

    under[1].choose();
    const auto grid = pages_[1].show();
    ASSERT_TRUE(grid);
    EXPECT_EQ(grid->what, screens::page_content::kind::table);
    ASSERT_EQ(grid->columns.size(), 2u);
    EXPECT_EQ(grid->columns[0].width, 4);
    EXPECT_EQ(grid->columns[1].width, 8);
    ASSERT_EQ(grid->rows.size(), 2u);
    EXPECT_EQ(grid->rows[0][0].text, "1");
    EXPECT_EQ(grid->rows[0][1].text, "two");
    EXPECT_EQ(grid->rows[1][1].text, "");

    lines("main_menu")[0].choose();
    const auto spots = pages_[2].show();
    ASSERT_TRUE(spots);
    ASSERT_EQ(spots->cells.size(), 1u);
    EXPECT_EQ(spots->cells[0].row, 1);
    EXPECT_EQ(spots->cells[0].column, 2);
    EXPECT_EQ(spots->cells[0].words.colour, screens::page_colour::blue);
    EXPECT_EQ(stream_.state(), 5u);
}

TEST_F(lua_page, of_a_list_runs_the_choice_and_opens_what_it_names) {
    const auto loaded = load_one(R"(
        local ss = starspeed
        ss.page("menu", function()
            return {kind = "list", lines = {
                {text = "count", choose = function() ss.vars.add("taken", 1) end},
                {text = "leave", choose = function() return "close" end},
                {text = "on", choose = function() return {open = "detail", arg = {n = 4}} end},
                "just words",
            }}
        end)
        ss.page("detail", function(arg) return {title = "n " .. arg.n} end)
        ss.menu_line("pause_menu", {label = "Menu", opens = "menu"}))");
    ASSERT_TRUE(loaded) << loaded.error().message;
    auto& page = opened();
    ASSERT_TRUE(page.show());
    using what = screens::page_answer::what;
    EXPECT_EQ(page.choose(0).then, what::stay);
    EXPECT_EQ(vars_["mod.m.taken"], 1);
    EXPECT_EQ(page.choose(1).then, what::close);
    EXPECT_EQ(page.choose(3).then, what::stay);
    const auto on = page.choose(2);
    EXPECT_EQ(on.then, what::open);
    ASSERT_TRUE(on.next);
    ASSERT_EQ(pages_.size(), 2u);
    EXPECT_EQ(pages_[1].name, "mod.m.detail");
    EXPECT_EQ(pages_[1].show()->title, "n 4");
    EXPECT_FALSE(logged("switched off"));
}

TEST_F(lua_page, is_opened_by_the_key_of_an_action_but_not_with_alt_held) {
    const auto loaded = load_one(R"(
        local ss = starspeed
        ss.register_action("mod.m.log", {"key:l"}, "fight", "log")
        ss.page("log", function() return {title = "Log"} end))");
    ASSERT_TRUE(loaded) << loaded.error().message;
    EXPECT_TRUE(
        starspeed::games::ui::binding_conflicts(actions_.defaults(), actions_.table()).empty());
    const auto pressed = [&](std::vector<std::string> codes) {
        auto bindings = actions_.defaults();
        starspeed::input::input_state in(bindings);
        for (const auto& code : codes)
            in.handle({starspeed::input::input_event::kind::button, code, true, 0, 0});
        return ext::service_ref<hooks::page_keys>(services_)->pressed(view_, in);
    };
    EXPECT_FALSE(pressed({"key:k"}));
    EXPECT_FALSE(pressed({"key:left_alt", "key:l"}));
    EXPECT_FALSE(pressed({"key:right_alt", "key:l"}));
    EXPECT_TRUE(pressed({"key:l"}));
    ASSERT_EQ(pages_.size(), 1u);
    EXPECT_EQ(pages_[0].show()->title, "Log");
}

TEST_F(lua_page, whose_function_answers_close_shows_nothing_and_leaves_its_mod_on) {
    const auto loaded = load_one(R"(
        local ss = starspeed
        local shown = 0
        ss.page("p", function()
            shown = shown + 1
            if shown == 1 then return {title = "Once"} end
            return "close"
        end)
        ss.menu_line("pause_menu", {label = "P", opens = "p"}))");
    ASSERT_TRUE(loaded) << loaded.error().message;
    auto& page = opened();
    ASSERT_TRUE(page.show());
    EXPECT_FALSE(*page.closed_by_choice);
    EXPECT_FALSE(page.show());
    EXPECT_TRUE(*page.closed_by_choice);
    EXPECT_TRUE(loader_->mod("m")->active());
    EXPECT_FALSE(logged("switched off"));
}

TEST_F(lua_page, that_fails_or_returns_nonsense_switches_its_mod_off_and_closes) {
    script_instructions_ = 1'000'000;
    const std::pair<const char*, const char*> cases[] = {
        {"error('broken page')", "broken page"},
        {"return 4", "neither a table nor"},
        {"return {kind = 'poster'}", "no kind of page"},
        {"return {lines = {{text = 'x', colour = 'mauve'}}}", "no colour"},
        {"return {lines = 'x'}", "is not a list"},
        {"return {kind = 'free', cells = {{row = 0, text = 'x'}}}", "counted from 1"},
        {"return {kind = 'list', lines = {{text = 'x', choose = 3}}}", "is not a function"},
        {"while true do end", "ran too long"},
    };
    std::vector<ext::found_mod> mods;
    for (std::size_t i = 0; i < std::size(cases); ++i) {
        const std::string id = "m" + std::to_string(i);
        file(id, "main.lua",
             std::string("starspeed.page('p', function() ") + cases[i].first +
                 " end)\nstarspeed.menu_line('pause_menu', {label = '" + id + "', opens = 'p'})");
        mods.push_back(found(id));
    }
    const auto loaded = load(mods);
    ASSERT_TRUE(loaded) << loaded.error().message;
    for (std::size_t left = std::size(cases); left > 0; --left) {
        const std::size_t i = std::size(cases) - left;
        ASSERT_EQ(lines("pause_menu").size(), left) << "a mod switched off has no line";
        auto& page = opened();
        EXPECT_FALSE(page.show()) << cases[i].first;
        EXPECT_TRUE(logged(cases[i].second)) << cases[i].second;
    }
    EXPECT_TRUE(lines("pause_menu").empty());
}

TEST_F(lua_page, whose_choice_fails_closes_it) {
    const auto loaded = load_one(R"(
        local ss = starspeed
        ss.page("p", function()
            return {kind = "list", lines = {{text = "x", choose = function() return {open = "nowhere"} end}}}
        end)
        ss.menu_line("pause_menu", {label = "P", opens = "p"}))");
    ASSERT_TRUE(loaded) << loaded.error().message;
    auto& page = opened();
    ASSERT_TRUE(page.show());
    EXPECT_EQ(page.choose(0).then, screens::page_answer::what::close);
    EXPECT_TRUE(logged("no page of the mod's"));
    EXPECT_FALSE(page.show());
}

TEST_F(lua_page, is_registered_by_the_main_chunk_and_every_page_opened_must_be_there) {
    for (const std::string source : {
             "starspeed.menu_line('pause_menu', {label = 'P', opens = 'gone'})",
             "starspeed.register_action('mod.m.a', {'key:o'}, 'fight', 'gone')",
             "starspeed.menu_line('trade', {label = 'P', opens = 'p'})",
             "starspeed.menu_line('pause_menu', {opens = 'p'})",
             "starspeed.page('mod.other.p', function() end)",
             "starspeed.page('p', function() end) starspeed.page('p', function() end)",
         }) {
        SCOPED_TRACE(source);
        EXPECT_FALSE(load_one(source));
        modules_ = {};
    }
}

TEST_F(lua_page, the_encounter_journal_example_keeps_talks_and_shows_them) {
    fs::create_directories(root_);
    fs::copy(fs::path(STARSPEED_SOURCE_DIR) / "mods/examples/encounter-journal",
             root_ / "encounter-journal", fs::copy_options::recursive);
    std::ifstream toml(root_ / "encounter-journal" / "mod.toml", std::ios::binary);
    const auto manifest =
        ext::parse_manifest(std::string(std::istreambuf_iterator<char>(toml), {}));
    ASSERT_TRUE(manifest) << manifest.error().message;
    EXPECT_TRUE(manifest->experimental);
    const auto loaded = load({{*manifest, root_ / "encounter-journal"}});
    ASSERT_TRUE(loaded) << loaded.error().message;
    loader_->new_game();
    EXPECT_TRUE(
        starspeed::games::ui::binding_conflicts(actions_.defaults(), actions_.table()).empty());

    const auto rows = [](screens::page_source& page) {
        std::vector<std::string> out;
        const auto content = page.show();
        if (content)
            for (const auto& line : content->lines)
                out.push_back(line.text);
        return out;
    };
    const auto open = [&](std::int64_t time, int system, const char* where, int species,
                          const char* who) {
        publish(hooks::talk_opened{hooks::species_number{static_cast<std::uint8_t>(species)}, 1,
                                   hooks::system_index{static_cast<std::uint16_t>(system)},
                                   "talk-" + std::string(who), time, who, where});
    };
    const auto say = [&](const char* who, int node, const char* text) {
        publish(hooks::talk_said{{}, "talk-" + std::string(who), "greeting", node, text, {}});
    };
    const auto choose = [&](const char* who, int id, const char* text) {
        publish(hooks::talk_chose{{}, "talk-" + std::string(who), "greeting", 0, id, text});
    };
    // A talk to its end, at a time of one year, two months and three days.
    open((360 + 60 + 3) * 4, 7, "Quiet Harbour", 5, "Wanderers");
    say("Wanderers", 1, "Well met, with 3 moons.");
    choose("Wanderers", 4, "We come in peace");
    choose("Wanderers", -1, "");
    say("Wanderers", 2, "Go on then.");
    publish(hooks::talk_closed{hooks::species_number{5}});
    const auto before_second = loader_->collect();
    // One broken off by the next, which says other words at the same node.
    open(0, 8, "Far Reach", 5, "Wanderers");
    say("Wanderers", 1, "Well met, with 9 moons.");
    open(0, 8, "Far Reach", 6, "Others");
    say("Others", 1, "Caf\xe9?");
    publish(hooks::talk_closed{hooks::species_number{6}});

    auto& visits = opened();
    EXPECT_EQ(visits.name, "mod.encounter-journal.visits");
    EXPECT_EQ(rows(visits),
              (std::vector<std::string>{"Species: all", "System: all", "0d, 1: Far Reach, Others",
                                        "0d, 1: Far Reach, Wanderers",
                                        "1y 2m 3d, 1: Quiet Harbour, Wanderers"}));
    const auto read = [&](std::size_t line) {
        EXPECT_EQ(visits.choose(line).then, screens::page_answer::what::open);
        return rows(pages_.back());
    };
    EXPECT_EQ(read(4), (std::vector<std::string>{"1y 2m 3d, cluster 1, Quiet Harbour",
                                                 "Well met, with 3 moons.", "> We come in peace",
                                                 "Go on then."}));
    EXPECT_EQ(read(3), (std::vector<std::string>{"0d, cluster 1, Far Reach",
                                                 "Well met, with 9 moons.", "(broken off)"}));
    // (Bytes beyond plain ASCII are kept as marks, so that the game can be saved.)
    EXPECT_EQ(read(2), (std::vector<std::string>{"0d, cluster 1, Far Reach", "Caf??"}));
    // One species only, chosen from the species met.
    EXPECT_EQ(visits.choose(0).then, screens::page_answer::what::open);
    auto pick = pages_.back();
    EXPECT_EQ(rows(pick), (std::vector<std::string>{"All", "Others", "Wanderers"}));
    EXPECT_EQ(pick.choose(2).then, screens::page_answer::what::close);
    EXPECT_EQ(rows(visits), (std::vector<std::string>{"Species: Wanderers", "System: all",
                                                      "0d, 1: Far Reach, Wanderers",
                                                      "1y 2m 3d, 1: Quiet Harbour, Wanderers"}));
    // An earlier saved game has the journal as it was then, and a loaded game shows everything.
    loader_->restore(before_second);
    publish(hooks::game_loaded{});
    EXPECT_EQ(rows(visits), (std::vector<std::string>{"Species: all", "System: all",
                                                      "1y 2m 3d, 1: Quiet Harbour, Wanderers"}));
    loader_->new_game();
    publish(hooks::game_started{1});
    EXPECT_EQ(rows(visits),
              (std::vector<std::string>{"Species: all", "System: all", "Nothing yet."}));
    EXPECT_TRUE(vars_.empty());
    EXPECT_EQ(stream_.state(), 5u);
}

TEST_F(lua_page, the_play_statistics_example_counts_a_game_and_keeps_the_counts) {
    fs::create_directories(root_);
    fs::copy(fs::path(STARSPEED_SOURCE_DIR) / "mods/examples/play-stats", root_ / "play-stats",
             fs::copy_options::recursive);
    std::ifstream toml(root_ / "play-stats" / "mod.toml", std::ios::binary);
    const auto manifest =
        ext::parse_manifest(std::string(std::istreambuf_iterator<char>(toml), {}));
    ASSERT_TRUE(manifest) << manifest.error().message;
    EXPECT_EQ(manifest->kind, ext::mod_kind::lua);
    const auto loaded = load({{*manifest, root_ / "play-stats"}});
    ASSERT_TRUE(loaded) << loaded.error().message;
    loader_->new_game();
    publish(hooks::fight_ended{2, 2, true, "won"});
    publish(hooks::fight_ended{2, 3, false, "lost"});
    publish(hooks::trade_completed{2, {1, 1, 4}, {7}});
    publish(hooks::trade_completed{9, {}, {3}});
    publish(hooks::deposit_mined{});
    publish(hooks::before_save{});
    EXPECT_EQ(vars_.at("mod.play-stats.fights_won"), 1);
    const std::vector<std::string> written{
        "play-stats: fel: fights 2 (won 1), trades 1 (given 3, received 1)",
        "play-stats: species 9: fights 0 (won 0), trades 1 (given 0, received 1)",
        "play-stats: deposits mined: 1"};
    EXPECT_EQ(log_, written);
    // The Pause menu's line shows them.
    ASSERT_EQ(lines("pause_menu").size(), 1u);
    EXPECT_EQ(lines("pause_menu")[0].item.label, "Statistics");
    auto page = opened();
    const auto table = [&] {
        std::vector<std::string> out;
        const auto content = page.show();
        if (content)
            for (const auto& row : content->rows) {
                std::string line;
                for (const auto& cell : row)
                    line += cell.text + "|";
                out.push_back(line);
            }
        return out;
    };
    EXPECT_EQ(table(), (std::vector<std::string>{"fel|2|1|1|", "species 9|0|0|1|", "||||",
                                                 "Deposits mined|1|||"}));
    // What it keeps comes back with the saved game, and a new game begins it again.
    const auto saved = loader_->collect();
    loader_->new_game();
    log_.clear();
    publish(hooks::before_save{});
    EXPECT_EQ(log_, (std::vector<std::string>{"play-stats: deposits mined: 0"}));
    EXPECT_EQ(table(),
              (std::vector<std::string>{"Nothing yet||||", "||||", "Deposits mined|0|||"}));
    loader_->restore(saved);
    log_.clear();
    publish(hooks::before_save{});
    EXPECT_EQ(log_, written);
}

namespace survey = starspeed::games::survey;
namespace trade = starspeed::games::trade;
using starspeed::games::star_system_info;

/// The rules underneath the overrides below: each notes what it was asked.
struct asked_rules {
    std::vector<std::string> log;
    int words_made = 0;
    bool wordless = false; ///< whether the talk has no word to insert
};

class plain_trade final : public hooks::trade_rules {
public:
    explicit plain_trade(asked_rules& a) : a_(a) {}
    trade::price_row prices(hooks::species_number species,
                            const trade::price_row& standard) const override {
        a_.log.push_back("prices " + std::to_string(species));
        return standard;
    }
    bool acceptable(int offered, int requested) const override {
        a_.log.push_back("acceptable");
        return offered >= requested;
    }

private:
    asked_rules& a_;
};
class plain_combat final : public hooks::combat_rules {
public:
    explicit plain_combat(asked_rules& a) : a_(a) {}
    std::int16_t damage_unit(int cluster, std::int64_t) const override {
        a_.log.push_back("unit " + std::to_string(cluster));
        return 192;
    }
    int hit_amount(hooks::species_number, int amount) const override {
        a_.log.push_back("hit");
        return amount;
    }
    int systems_hit(starspeed::games::combat::ship_systems&, hooks::species_number,
                    hooks::hit_effect, int, core::rng&) const override {
        return 0;
    }
    hooks::approach_rules approach(hooks::species_number,
                                   const hooks::approach_rules& standard) const override {
        return standard;
    }

private:
    asked_rules& a_;
};
class plain_mining final : public hooks::mining_rules {
public:
    explicit plain_mining(asked_rules& a) : a_(a) {}
    survey::mine_result mine(survey::mining_hold& hold, survey::mining_site& site,
                             trade::holdings* cargo) const override {
        a_.log.push_back("mine");
        return survey::mine_into(hold, site, cargo);
    }

private:
    asked_rules& a_;
};
class plain_ending final : public hooks::ending_rules {
public:
    explicit plain_ending(asked_rules& a) : a_(a) {}
    bool ends_at(const entt::registry& world, entt::entity system) const override {
        const int index = world.get<star_system_info>(system).index;
        a_.log.push_back("ends " + std::to_string(index));
        return index == 3;
    }
    hooks::ending_outcome outcome(hooks::campaign_view&) override { return {}; }

private:
    asked_rules& a_;
};
class plain_talk final : public hooks::talk_actions {
public:
    explicit plain_talk(asked_rules& a) : a_(a) {}
    hooks::talk_result run(hooks::campaign_view&, const hooks::talk_call& call) override {
        a_.log.push_back("action " + call.name + " " + call.arg);
        hooks::talk_result done{call.name == "known", call.name == "known" ? "trade" : "", {}};
        if (call.name == "known")
            done.follow_args.numbers["table"] = 7;
        return done;
    }
    void opened(hooks::campaign_view&, hooks::species_number) override {}
    std::function<std::string(int)> insert(hooks::campaign_view&, hooks::species_number) override {
        ++a_.words_made;
        if (a_.wordless)
            return {};
        return [](int node) { return "word " + std::to_string(node); };
    }

private:
    asked_rules& a_;
};
class plain_world final : public hooks::world_events {
public:
    explicit plain_world(asked_rules& a) : a_(a) {}
    void leg_flown(hooks::campaign_view&, int time) override {
        a_.log.push_back("leg " + std::to_string(time));
    }
    void arrived(hooks::campaign_view& view, entt::entity system) override {
        a_.log.push_back("arrived " +
                         std::to_string(view.world().get<star_system_info>(system).index));
    }
    bool fight_won(hooks::campaign_view&, hooks::species_number species, int level) override {
        a_.log.push_back("won " + std::to_string(species) + " " + std::to_string(level));
        return true;
    }
    bool spares_base(hooks::campaign_view&, hooks::species_number, entt::entity) override {
        return false;
    }
    void base_beaten(hooks::campaign_view&, entt::entity) override {}
    void ship_lost(hooks::campaign_view&) override {}
    hooks::home_refit_state home_visit(hooks::campaign_view&,
                                       hooks::home_refit_state arriving) override {
        return arriving;
    }
    hooks::pod_trip pod(hooks::campaign_view&) override { return {}; }

private:
    asked_rules& a_;
};
class plain_species final : public hooks::species_rules {
public:
    explicit plain_species(asked_rules& a) : a_(a) {}
    void start(hooks::campaign_view&, hooks::variable_map&) override {}
    void take_stock(hooks::campaign_view&, hooks::variable_map&) override {
        a_.log.push_back("stock");
    }
    void settle_tally(hooks::campaign_view&, hooks::variable_map&,
                      hooks::species_number species) override {
        a_.log.push_back("settle " + std::to_string(species));
    }

private:
    asked_rules& a_;
};

class lua_rules : public lua_mods {
protected:
    void SetUp() override {
        lua_mods::SetUp();
        services_.provide<hooks::trade_rules>("game", std::make_unique<plain_trade>(asked_));
        services_.provide<hooks::combat_rules>("game", std::make_unique<plain_combat>(asked_));
        services_.provide<hooks::mining_rules>("game", std::make_unique<plain_mining>(asked_));
        services_.provide<hooks::ending_rules>("game", std::make_unique<plain_ending>(asked_));
        services_.provide<hooks::talk_actions>("game", std::make_unique<plain_talk>(asked_));
        services_.provide<hooks::world_events>("game", std::make_unique<plain_world>(asked_));
        services_.provide<hooks::species_rules>("game", std::make_unique<plain_species>(asked_));
        for (std::uint16_t i : {std::uint16_t{1}, std::uint16_t{3}}) {
            const auto e = view_.world().create();
            view_.world().emplace<star_system_info>(e).index = i;
            systems_.push_back(e);
        }
    }
    template <class T> T& rule() { return *ext::service_ref<T>(services_); }
    bool switched_off() const {
        return std::any_of(log_.begin(), log_.end(), [](const std::string& line) {
            return line.find("switched off") != std::string::npos;
        });
    }
    hooks::talk_result act(const std::string& name, const std::string& arg = {}) {
        hooks::talk_call call{hooks::species_number{2}, name, arg, &view_.vars(), {}};
        return rule<hooks::talk_actions>().run(view_, call);
    }
    survey::mine_result mine() { return rule<hooks::mining_rules>().mine(hold_, site_, &cargo_); }
    /// Every rule asked once, and what each answered.
    std::string ask_all() {
        trade::price_row row;
        row.sells[0] = 7, row.buys[22] = 9;
        const auto prices = rule<hooks::trade_rules>().prices(hooks::species_number{2}, row);
        auto word = rule<hooks::talk_actions>().insert(view_, hooks::species_number{2});
        const auto done = act("known", "x");
        site_.deposit = 1;
        const auto mined = mine();
        auto& vars = view_.vars();
        auto& world = rule<hooks::world_events>();
        world.leg_flown(view_, 40);
        world.arrived(view_, systems_[1]);
        const bool mend = world.fight_won(view_, hooks::species_number{2}, 3);
        rule<hooks::species_rules>().take_stock(view_, vars);
        rule<hooks::species_rules>().settle_tally(view_, vars, hooks::species_number{2});
        std::string out;
        const auto say = [&](auto value) { out += std::to_string(value) + ","; };
        say(prices.sells[0]), say(prices.buys[22]);
        say(rule<hooks::trade_rules>().acceptable(5, 4));
        say(rule<hooks::combat_rules>().damage_unit(2, 100));
        say(rule<hooks::combat_rules>().hit_amount(hooks::species_number{2}, 60));
        say(static_cast<int>(mined)), say(site_.deposit), say(hold_.pods), say(hold_.stock[1]);
        say(cargo_.resources[1]);
        say(rule<hooks::ending_rules>().ends_at(view_.world(), systems_[0]));
        say(rule<hooks::ending_rules>().ends_at(view_.world(), systems_[1]));
        say(done.handled), out += done.follow_up + "," + word(6) + ",";
        say(mend);
        return out;
    }

    asked_rules asked_;
    std::deque<screens::page_source> pages_;
    paging_view view_{pages_};
    std::vector<entt::entity> systems_;
    survey::mining_hold hold_;
    survey::mining_site site_;
    trade::holdings cargo_;
};

constexpr const char* every_rule[] = {
    "trade.prices",       "trade.acceptable",    "trade.refuse",   "combat.damage_unit",
    "combat.hit_amount",  "mining.mine",         "ending.ends_at", "talk.action",
    "talk.insert",        "world.leg_flown",     "world.arrived",  "world.fight_won",
    "species.take_stock", "species.settle_tally"};

TEST_F(lua_rules, passed_through_answer_as_underneath_and_ask_it_once) {
    std::string source;
    for (const char* name : every_rule)
        source += std::string("starspeed.override('") + name +
                  "', function(base, a) return base(a) end)\n";
    ASSERT_TRUE(load_one(source));
    const std::string answered = ask_all();
    EXPECT_FALSE(switched_off()) << (log_.empty() ? "" : log_[0]);
    EXPECT_EQ(answered, "7,9,1,192,60,0,17,2,1,1,0,1,1,trade,word 6,1,");
    EXPECT_EQ(asked_.words_made, 1);
    EXPECT_EQ(asked_.log,
              (std::vector<std::string>{"prices 2", "action known x", "mine", "leg 40", "arrived 3",
                                        "won 2 3", "stock", "settle 2", "acceptable", "unit 2",
                                        "hit", "ends 1", "ends 3"}));
    EXPECT_EQ(stream_.state(), 5u);
}

TEST_F(lua_rules, answer_as_the_mod_says) {
    ASSERT_TRUE(load_one(R"(
        local ss = starspeed
        local function over(name, fn) ss.override(name, fn) end
        over("trade.prices", function(base, a) local r = base(a) r.sells[1] = 200 return r end)
        over("trade.acceptable", function() return {acceptable = false} end)
        over("combat.damage_unit", function(base, a) return {unit = base(a).unit * 2} end)
        over("combat.hit_amount", function(base, a) return {amount = a.amount // 2} end)
        over("ending.ends_at", function(base, a) return {ends = not base(a).ends} end)
        over("talk.action", function() return {handled = true, follow_up = "ending"} end)
        over("talk.insert", function(base, a) return {text = base(a).text .. "!"} end)
        over("world.leg_flown", function() end)
        over("world.arrived", function(base) base({system = 1}) end)
        over("world.fight_won", function(base, a) return {mend = not base(a).mend} end)
        over("species.take_stock", function() end)
        over("species.settle_tally", function(base, a) base(a) base = nil end)
    )"));
    const std::string answered = ask_all();
    EXPECT_FALSE(switched_off()) << (log_.empty() ? "" : log_[0]);
    EXPECT_EQ(answered, "200,9,0,384,30,0,17,2,1,1,1,0,1,ending,word 6!,0,");
    // What was not asked underneath did not happen.
    EXPECT_EQ(asked_.log, (std::vector<std::string>{"prices 2", "mine", "arrived 1", "won 2 3",
                                                    "settle 2", "unit 2", "ends 1", "ends 3"}));
}

// The contract of a rule that changes the state: replaced, passed through, changed after `base`,
// and failing after it.
TEST_F(lua_rules, write_back_what_mining_comes_to) {
    playing_ = true;
    ASSERT_TRUE(load_one(R"(
        starspeed.override("mining.mine", function(base, a)
            local how = starspeed.vars.get("how")
            if how == 1 then
                return {result = "mined", deposit = a.deposit + 16, pods = a.pods, stock = {9, 0, 0, 0, 0},
                        cargo = {5, 0, 0, 0}}
            end
            local r = base(a)
            if how == 3 then r.pods = r.pods + 1 end
            if how == 4 then error("after") end
            return r
        end))"));
    const auto begin = [&](int how) {
        vars_["how"] = how;
        hold_ = {};
        site_ = {};
        site_.deposit = 1;
        cargo_ = {};
        asked_.log.clear();
    };
    begin(1);
    EXPECT_EQ(mine(), survey::mine_result::mined);
    EXPECT_TRUE(asked_.log.empty());
    EXPECT_EQ(hold_.pods, 3);
    EXPECT_EQ(hold_.stock[0], 9);
    EXPECT_EQ(site_.deposit, 0x11);
    EXPECT_EQ(cargo_.resources[0], 5);
    for (const int how : {2, 3, 4}) {
        begin(how);
        EXPECT_EQ(mine(), survey::mine_result::mined) << how;
        EXPECT_EQ(asked_.log, std::vector<std::string>{"mine"}) << how;
        EXPECT_EQ(hold_.pods, how == 3 ? 3 : 2) << how;
        EXPECT_EQ(hold_.stock[1], 1) << how;
        EXPECT_EQ(site_.deposit, 0x11) << how;
        EXPECT_EQ(cargo_.resources[1], 1) << how;
    }
    EXPECT_TRUE(switched_off());
    EXPECT_EQ(stream_.state(), 5u);
}

/// A game's list of six items: two fitted, the tank's contents and three carried.
std::shared_ptr<const trade::item_table> six_items() {
    auto made = trade::item_table::make({{"a", "f", "", trade::item_kind::fitted, false},
                                         {"b", "f", "", trade::item_kind::fitted, false},
                                         {"fuel", "f", "", trade::item_kind::tank, false},
                                         {"c", "g", "", trade::item_kind::carried, false},
                                         {"d", "g", "", trade::item_kind::carried, false},
                                         {"e", "g", "", trade::item_kind::carried, false}});
    return std::make_shared<const trade::item_table>(std::move(*made));
}

TEST_F(lua_rules, lists_of_prices_and_cargo_are_as_long_as_the_games_list_of_items) {
    playing_ = true;
    ASSERT_TRUE(load_one(R"(
        local ss = starspeed
        ss.override("trade.prices", function(base, a)
            ss.vars.add("seen_prices", #a.sells + #a.buys)
            a.sells[6] = 9
            return a
        end)
        ss.override("mining.mine", function(base, a)
            ss.vars.add("seen_cargo", #a.cargo)
            return {result = "mined", deposit = a.deposit, pods = a.pods, stock = a.stock, cargo = {4, 5, 6}}
        end))"));
    trade::price_row row(6);
    row.sells[0] = 1;
    const auto answer = rule<hooks::trade_rules>().prices(hooks::species_number{2}, row);
    EXPECT_EQ(vars_["mod.m.seen_prices"], 12);
    EXPECT_EQ(answer.sells, (std::vector<std::uint8_t>{1, 0, 0, 0, 0, 9}));
    EXPECT_EQ(answer.buys.size(), 6u);
    cargo_ = trade::holdings(six_items());
    site_.deposit = 1;
    EXPECT_EQ(mine(), survey::mine_result::mined);
    EXPECT_EQ(vars_["mod.m.seen_cargo"], 3);
    EXPECT_EQ(cargo_.resources, (std::vector<std::int32_t>{4, 5, 6}));
    EXPECT_FALSE(switched_off());
}

TEST_F(lua_rules, a_list_of_the_wrong_length_for_the_games_items_stops_the_mod) {
    const std::pair<const char*, const char*> cases[] = {
        {"'trade.prices', function(_, a) a.buys[7] = 1 return a end", "must each list 6 prices"},
        {"'trade.prices', function(_, a) a.sells = {1, 2} return a end", "must each list 6 prices"},
        {"'mining.mine', function(_, a) return {result = 'mined', deposit = a.deposit, pods = "
         "a.pods, "
         "stock = a.stock, cargo = {1, 2}} end",
         "cargo must list 3 counts"},
        {"'mining.mine', function(base, a) a.cargo = {1} return base(a) end",
         "cargo must list 3 counts"},
    };
    std::vector<ext::found_mod> mods;
    for (std::size_t i = 0; i < std::size(cases); ++i) {
        const std::string id = "w" + std::to_string(i);
        file(id, "main.lua", std::string("starspeed.override(") + cases[i].first + ")");
        mods.push_back(found(id));
    }
    ASSERT_TRUE(load(mods));
    // (Each answer that will not do is asked again underneath: the standard row, the program's own
    // mining.)
    trade::price_row row(6);
    row.sells[2] = 3;
    const auto answer = rule<hooks::trade_rules>().prices(hooks::species_number{2}, row);
    EXPECT_EQ(answer.sells, row.sells);
    EXPECT_EQ(answer.buys, row.buys);
    cargo_ = trade::holdings(six_items());
    site_.deposit = 1;
    hold_ = {};
    hold_.pods = 2;
    EXPECT_EQ(mine(), survey::mine_result::mined);
    EXPECT_EQ(hold_.pods, 1);
    EXPECT_EQ(cargo_.resources.size(), 3u);
    ASSERT_EQ(log_.size(), std::size(cases));
    for (std::size_t i = 0; i < std::size(cases); ++i)
        EXPECT_TRUE(std::any_of(log_.begin(), log_.end(), [&](const std::string& line) {
            return line.find(cases[i].second) != std::string::npos;
        })) << cases[i].second;
}

TEST_F(lua_rules, are_asked_underneath_when_the_answer_will_not_do) {
    const std::pair<const char*, const char*> cases[] = {
        {"'combat.damage_unit', function() return {unit = 0} end", "unit is not 1 to 32767"},
        {"'talk.action', function() return {handled = true, follow_up = 'dance'} end",
         "follow_up is not"},
        {"'mining.mine', function(_, a) return {result = 'mined', deposit = 17, pods = 1, "
         "stock = a.stock, cargo = a.cargo} end",
         "no deposit was chosen"},
        {"'trade.prices', function(_, a) a.sells[1] = 256 return a end", "in range"},
        {"'world.arrived', function(base) base({system = 99}) end", "no such system"},
        {"'species.settle_tally', function(base) base({species = 77}) end",
         "not one of the game's aliens"},
    };
    std::vector<ext::found_mod> mods;
    for (std::size_t i = 0; i < std::size(cases); ++i) {
        const std::string id = "m" + std::to_string(i);
        file(id, "main.lua", std::string("starspeed.override(") + cases[i].first + ")");
        mods.push_back(found(id));
    }
    ASSERT_TRUE(load(mods));
    EXPECT_EQ(rule<hooks::combat_rules>().damage_unit(1, 0), 192);
    EXPECT_EQ(act("known").follow_up, "trade");
    EXPECT_EQ(mine(), survey::mine_result::no_deposit);
    EXPECT_EQ(hold_.pods, 3);
    EXPECT_EQ(rule<hooks::trade_rules>().prices(hooks::species_number{2}, {}).sells[0], 0);
    rule<hooks::world_events>().arrived(view_, systems_[0]);
    rule<hooks::species_rules>().settle_tally(view_, view_.vars(), hooks::species_number{2});
    EXPECT_EQ(asked_.log, (std::vector<std::string>{"unit 1", "action known ", "mine", "prices 2",
                                                    "arrived 1", "settle 2"}));
    ASSERT_EQ(log_.size(), std::size(cases));
    for (std::size_t i = 0; i < std::size(cases); ++i)
        EXPECT_NE(log_[i].find(cases[i].second), std::string::npos) << log_[i];
}

TEST_F(lua_rules, give_no_word_to_a_talk_that_has_none_to_insert) {
    ASSERT_TRUE(
        load_one("starspeed.override('talk.insert', function() return {text = 'mine'} end)"));
    auto& talk = rule<hooks::talk_actions>();
    EXPECT_EQ(talk.insert(view_, hooks::species_number{2})(4), "mine");
    asked_.wordless = true;
    EXPECT_FALSE(talk.insert(view_, hooks::species_number{2}));
}

// A pass-through override of talk.action keeps the arguments of the follow-up the layer beneath
// answered; one that changes the follow-up drops them.
TEST_F(lua_rules, keep_the_follow_up_arguments_of_the_layer_beneath) {
    ASSERT_TRUE(load_one(R"(
        starspeed.override("talk.action", function(base, a)
            local r = base(a)
            if a.arg == "swap" then r.follow_up = "ending" end
            return r
        end))"));
    const auto kept = act("known", "x");
    EXPECT_EQ(kept.follow_up, "trade");
    EXPECT_EQ(kept.follow_args.number("table", -1), 7);
    const auto changed = act("known", "swap");
    EXPECT_EQ(changed.follow_up, "ending");
    EXPECT_EQ(changed.follow_args.number("table", -1), -1);
}

TEST_F(lua_rules, an_action_may_ask_the_flow_to_open_a_screen) {
    playing_ = true;
    ASSERT_TRUE(load_one(R"(
        starspeed.action("mod.m.go", function(call)
            if call.arg == "bad" then return {open = "Not A Screen"} end
            if call.arg == "talk" then return {open = "talk"} end
            if call.arg == "num" then return {open = 5} end
            if call.arg == "mix" then return {open = "trade", follow_up = "ending"} end
            return {open = "system_page"}
        end))"));
    const auto opened = act("mod.m.go", "ok");
    EXPECT_TRUE(opened.handled);
    EXPECT_EQ(opened.follow_up, "system_page");
    EXPECT_FALSE(switched_off());
    EXPECT_FALSE(act("mod.m.go", "bad").handled);
    EXPECT_TRUE(switched_off());
    modules_ = {};
    ASSERT_TRUE(load_one(R"(
        starspeed.action("mod.m.go", function(call)
            return {open = call.arg}
        end))"));
    EXPECT_FALSE(act("mod.m.go", "talk").handled);
    EXPECT_TRUE(switched_off());
    // (Only the pages a conversation may hand over to, and not with the older fields.)
    for (const char* arg : {"chart", "main_menu", "cockpit", "mix", "num"}) {
        modules_ = {};
        ASSERT_TRUE(load_one(R"(
            starspeed.action("mod.m.go", function(call)
                if call.arg == "mix" then return {open = "trade", follow_up = "ending"} end
                if call.arg == "num" then return {open = 5} end
                return {open = call.arg}
            end))"));
        EXPECT_FALSE(act("mod.m.go", arg).handled) << arg;
        EXPECT_TRUE(switched_off()) << arg;
    }
    for (const char* arg : {"trade", "engine_room", "status_page", "ship_view", "ending"}) {
        modules_ = {};
        ASSERT_TRUE(load_one(R"(
            starspeed.action("mod.m.go", function(call) return {open = call.arg} end))"));
        EXPECT_EQ(act("mod.m.go", arg).follow_up, arg);
    }
}

TEST_F(lua_rules, include_actions_a_mod_names_for_itself) {
    playing_ = true;
    ASSERT_TRUE(load_one(R"(
        starspeed.action("mod.m.bless", function(call)
            if call.arg == "no" then return {handled = false, follow_up = ""} end
            if call.arg == "fail" then error("no blessing") end
            starspeed.vars.add("blessings", 1)
            return {handled = true, follow_up = "trade"}
        end))"));
    const auto blessed = act("mod.m.bless", "yes");
    EXPECT_TRUE(blessed.handled);
    EXPECT_EQ(blessed.follow_up, "trade");
    EXPECT_EQ(vars_["mod.m.blessings"], 1);
    EXPECT_TRUE(asked_.log.empty());
    EXPECT_FALSE(act("mod.m.bless", "no").handled);
    EXPECT_TRUE(act("known").handled);
    EXPECT_FALSE(act("mod.m.bless", "fail").handled);
    EXPECT_TRUE(switched_off());
    EXPECT_EQ(asked_.log, (std::vector<std::string>{"action mod.m.bless no", "action known ",
                                                    "action mod.m.bless fail"}));
    modules_ = {};
    EXPECT_FALSE(load_one("starspeed.action('bless', function() end)"));
}

namespace combat = starspeed::games::combat;

/// The species underneath: it notes what it is asked and moves the ship it thinks for.
class plain_enemy final : public combat::dos_enemy_species {
public:
    explicit plain_enemy(std::vector<std::string>& log) : log_(log) {}
    int number() const override { return 2; }
    void spawn_encounter(combat::world& w, int level, int stage) const override {
        log_.push_back("spawn " + std::to_string(level) + " " + std::to_string(stage));
        const int n = w.allocate();
        w.objects[static_cast<std::size_t>(n)].set_state(0x205);
    }
    void think(combat::world& w, int index, const combat::senses& s) const override {
        log_.push_back("think " + std::to_string(index) + (s.player_firing ? " firing" : "") +
                       (s.may_dodge ? " dodge" : ""));
        w.objects[static_cast<std::size_t>(index)].speed = 10;
    }
    void before_remove(combat::world&, int index) const override {
        log_.push_back("remove " + std::to_string(index));
    }

private:
    std::vector<std::string>& log_;
};

class plain_fights final : public hooks::fight_rules {
public:
    explicit plain_fights(std::vector<std::string>& log) : log_(log) {}
    std::shared_ptr<const combat::enemy_species> species(hooks::species_number number,
                                                         const hooks::fight_data&) const override {
        if (number != hooks::species_number{2})
            return nullptr;
        return std::make_shared<plain_enemy>(log_);
    }

private:
    std::vector<std::string>& log_;
};

class lua_species : public lua_mods {
protected:
    void SetUp() override {
        lua_mods::SetUp();
        services_.provide<hooks::fight_rules>("game", std::make_unique<plain_fights>(asked_));
        traits_.fight = "own";
        // The ship's two, and an enemy.
        world_.allocate();
        world_.objects[0].set_state(0x103);
        world_.allocate();
        world_.objects[1].set_state(0x103);
    }
    std::shared_ptr<const combat::enemy_species> species(int number) {
        const hooks::fight_data data{
            combat::original_stats_book(), from_game_,
            [this](hooks::species_number n) -> const hooks::species_traits* {
                return n == hooks::species_number{3} || n == hooks::species_number{5} ? &traits_
                                                                                      : nullptr;
            }};
        return ext::service_ref<hooks::fight_rules>(services_)->species(
            hooks::species_number{static_cast<std::uint8_t>(number)}, data);
    }
    bool switched_off() const {
        return std::any_of(log_.begin(), log_.end(), [](const std::string& line) {
            return line.find("switched off") != std::string::npos;
        });
    }

    std::vector<std::string> asked_;
    std::map<std::string, core::byte_vector> from_game_;
    hooks::species_traits traits_;
    combat::world world_{combat::environment{}};
};

TEST_F(lua_species, passed_through_do_as_the_species_underneath) {
    ASSERT_TRUE(load_one(R"(starspeed.species(2, {
        think = function(base, i, senses) base(i, senses) end,
        spawn = function(base, level, stage) base() end,
    }))"));
    const auto made = species(2);
    ASSERT_TRUE(made);
    EXPECT_EQ(made->number(), 2);
    made->dos()->spawn_encounter(world_, 1, 7);
    made->dos()->think(world_, 2, {true, false});
    made->dos()->before_remove(world_, 2);
    EXPECT_EQ(asked_, (std::vector<std::string>{"spawn 1 7", "think 2 firing", "remove 2"}));
    EXPECT_EQ(world_.count, 3);
    EXPECT_FALSE(switched_off());
    EXPECT_FALSE(species(4));
}

TEST_F(lua_species, set_a_fight_up_and_fly_their_ships) {
    ASSERT_TRUE(load_one(R"(starspeed.species(2, {
        spawn = function(base, level)
            base(3, 1)
            local n = fight.allocate()
            local ship = fight.object(n)
            ship.category, ship.owner = 5, 2
            ship.x, ship.y, ship.target = 0, 1000, 0
            ship.heading = -1
            print(n, fight.count, fight.level, fight.phase, level)
        end,
        think = function(base, i, senses)
            base()
            local ship = fight.object(i)
            local a = fight.aim_at(i, 0)
            print(a.dy, fight.gap_to_player(i), ship.speed, ship.heading, senses.may_dodge)
            ship.speed = ship.speed + 5
            ship.want_yaw = a.yaw_error
            ship.part_offset = {1, 2, 3}
            fight.sound(13)
        end,
    }))"));
    const auto made = species(2);
    made->dos()->spawn_encounter(world_, 1, 7);
    EXPECT_EQ(asked_, std::vector<std::string>{"spawn 3 1"});
    ASSERT_EQ(world_.count, 4);
    EXPECT_EQ(world_.objects[3].y, 1000);
    EXPECT_EQ(world_.objects[3].heading, 0xFFFF);
    made->dos()->think(world_, 3, {false, true});
    EXPECT_EQ(world_.objects[3].speed, 15);
    EXPECT_EQ(world_.objects[3].part_offset, (std::array<std::int16_t, 3>{1, 2, 3}));
    ASSERT_EQ(world_.events.size(), 1u);
    EXPECT_EQ(world_.events[0].value, 13);
    EXPECT_FALSE(switched_off()) << log_.back();
}

TEST_F(lua_species, ask_for_a_sound_by_its_name) {
    ASSERT_TRUE(common::add_game_data(
        data_, "cues.json",
        R"({"cues": {"effect.cockpit.hit": {"sources": [{"driver": "any", "effect": 10}]}}})"));
    ASSERT_TRUE(load_one(R"(starspeed.species(2, {think = function()
        fight.sound("effect.cockpit.hit")
        fight.sound("effect.no.such")
        fight.sound(13)
    end}))"));
    const auto made = species(2);
    made->dos()->think(world_, 1, {});
    made->dos()->think(world_, 1, {});
    std::vector<int> heard;
    for (const auto& event : world_.events)
        heard.push_back(event.value);
    EXPECT_EQ(heard, (std::vector<int>{10, 13, 10, 13}));
    EXPECT_FALSE(switched_off()) << log_.back();
    ASSERT_EQ(log_.size(), 1u);
    EXPECT_EQ(log_[0], "m: the game has no sound called 'effect.no.such'");
}

TEST_F(lua_species, fight_the_ships_of_a_maker_of_the_mods_own) {
    ASSERT_TRUE(load_one(R"(starspeed.species_maker("own", {
        spawn = function(base) base() fight.object(fight.allocate()).category = 5 end,
    }))"));
    const auto made = species(3); // (no species underneath flies it)
    ASSERT_TRUE(made);
    EXPECT_EQ(made->number(), 3);
    made->dos()->spawn_encounter(world_, 0, 0);
    made->dos()->think(world_, 2, {});
    EXPECT_EQ(world_.count, 3);
    EXPECT_TRUE(asked_.empty());
    EXPECT_FALSE(switched_off());
}

TEST_F(lua_species, tell_a_makers_functions_the_species_they_fly) {
    // Species 3 and 5 both name the maker "own": its functions are told which, after what they were
    // given before (so a function that takes fewer is as it was).
    ASSERT_TRUE(load_one(R"(starspeed.species_maker("own", {
        spawn = function(base, level, stage, species)
            fight.object(fight.allocate()).timer = species * 100 + level * 10 + stage
        end,
        think = function(base, i, senses, species) fight.object(i).cooldown = species end,
    }))"));
    for (const int number : {3, 5}) {
        const auto made = species(number);
        ASSERT_TRUE(made);
        made->dos()->spawn_encounter(world_, 2, 1);
        const int ship = world_.count - 1;
        EXPECT_EQ(world_.objects[static_cast<std::size_t>(ship)].timer, number * 100 + 21);
        made->dos()->think(world_, ship, {});
        EXPECT_EQ(world_.objects[static_cast<std::size_t>(ship)].cooldown, number);
    }
    EXPECT_FALSE(switched_off()) << (log_.empty() ? "" : log_.back());
}

TEST_F(lua_species, leave_the_fight_to_the_species_underneath_when_they_fail) {
    ASSERT_TRUE(load_one(R"(starspeed.species(2, {
        think = function(base, i) base() fight.object(i).target = 30 end,
    }))"));
    const auto made = species(2);
    made->dos()->think(world_, 0, {});
    EXPECT_TRUE(switched_off());
    EXPECT_EQ(world_.objects[0].target, -1);
    made->dos()->think(world_, 1, {});
    EXPECT_EQ(asked_, (std::vector<std::string>{"think 0", "think 1"}));
}

TEST_F(lua_species, ask_underneath_once_for_a_mod_that_fails_before_it_does) {
    const char* const cases[] = {
        "error('no')",
        "fight.object(30)",
        "fight.remove(0)",
        "fight.flee(1, 5000)",
        "fight.object(0).shields = 1",
        "fight.object(0).speed = 40000",
        "fight.count = 3",
        "fight.fire_bolt(0, 0, 100, 1, 1)", // (this world has nothing to aim with)
        "base(30)",
    };
    std::vector<ext::found_mod> mods;
    for (std::size_t i = 0; i < std::size(cases); ++i) {
        const std::string id = "m" + std::to_string(i);
        file(id, "main.lua",
             "starspeed.species(2, {think = function(base, i) " + std::string(cases[i]) + " end})");
        mods.push_back(found(id));
    }
    ASSERT_TRUE(load(mods));
    species(2)->dos()->think(world_, 1, {});
    EXPECT_EQ(asked_, std::vector<std::string>{"think 1"});
    EXPECT_EQ(log_.size(), std::size(cases));
}

TEST_F(lua_species, keep_a_nested_calls_lack_of_memory_inside_the_mod) {
    ASSERT_TRUE(load_one(R"(
        local ss = starspeed
        ss.species(2, {think = function(base) base() end})
        ss.species(2, {think = function(base, i)
            local held = {}
            for n = 1, 4096 do held[n] = false end
            local n, size = 0, 1 << 25
            while size >= 1 do
                local ok, more = pcall(function() return string.rep("x", size) .. n end)
                if ok then n = n + 1 held[n] = more else size = size // 2 end
            end
            local head
            pcall(function() while true do head = {head} end end)
            print("used KB", collectgarbage("count"), n)
            local ok, why = pcall(base)
            print("base", ok, why)
        end}))"));
    const auto made = species(2);
    EXPECT_NO_THROW(made->dos()->think(world_, 1, {}));
    EXPECT_EQ(asked_, std::vector<std::string>{"think 1"});
}

TEST_F(lua_species, keep_fight_and_base_for_the_call_they_are_given_to) {
    ASSERT_TRUE(load_one(R"(
        local kept, ship, base_of
        starspeed.species(2, {think = function(base, i)
            if kept then
                print(fight ~= nil, pcall(kept.allocate))
            end
            kept, ship, base_of = fight, fight.object(i), base
        end})
        starspeed.on("game_started", function()
            print(fight, pcall(kept.allocate), pcall(function() return ship.speed end), pcall(base_of))
        end))"));
    species(2)->dos()->think(world_, 1, {});
    species(2)->dos()->think(world_, 1, {});
    EXPECT_FALSE(switched_off()) << log_.back();
}

TEST_F(lua_species, are_registered_with_what_a_species_has) {
    EXPECT_FALSE(load_one("starspeed.species(2, {fly = function() end})"));
    modules_ = {};
    EXPECT_FALSE(load_one("starspeed.species(2, {})"));
    modules_ = {};
    EXPECT_FALSE(load_one("starspeed.species(1, {think = function() end})"));
    modules_ = {};
    EXPECT_FALSE(load_one("starspeed.species_maker('', {think = function() end})"));
}

TEST_F(lua_mods, are_shown_a_species_as_the_data_files_give_it) {
    data_.species_entries[2] =
        R"({"number": 2, "name": "one", "clusters": [1, 3], "rating": {"1": {"destroyed": 5}}})";
    file("m", "main.lua", R"(
        local ss = starspeed
        local two = ss.species_traits(2)
        print(two.name, two.clusters[2], two.rating["1"].destroyed)
        two.name = "changed"
        print(ss.species_traits(2).name, ss.species_traits(9)))");
    ASSERT_TRUE(load({found("m")}));
    EXPECT_EQ(log_, (std::vector<std::string>{
                        "m: it uses species_traits, which is experimental: its mod.toml should say "
                        "'experimental = true'",
                        "m: one\t3\t5", "m: one\tnil"}));
}

TEST_F(lua_mods, are_not_told_of_experimental_parts_they_declare) {
    file("m", "main.lua", "starspeed.species_traits(2) starspeed.on('talk_said', function() end)");
    auto mod = found("m");
    mod.manifest.experimental = true;
    ASSERT_TRUE(load({mod}));
    EXPECT_TRUE(log_.empty());
}

// ---- 3D scenes ---------------------------------------------------------------------------------

/// A scene a script registered, played on a director of its own (no screen): resumed when what it
/// waits for has come, a tick at a time, as the scene's screen runs it.
struct scene_run {
    starspeed::test::toys::rig rig;
    std::unique_ptr<starspeed::games::scene3d::director> scene;
    std::shared_ptr<starspeed::games::scene3d::scene_script> script;
    starspeed::games::scene3d::scene_script::state last =
        starspeed::games::scene3d::scene_script::state::waiting;
    std::vector<std::int64_t> resumed_at;

    scene_run(lua_mod_loader& loader, const std::string& name, const std::string& args = {},
              const std::function<void(starspeed::games::scene3d::director_setup&)>& adjust = {}) {
        starspeed::games::scene3d::director_setup setup;
        setup.env = rig.env();
        setup.models =
            [](std::string_view,
               std::string_view) -> core::result<starspeed::games::scene3d::found_model> {
            return starspeed::games::scene3d::found_model{3, 40};
        };
        setup.log = true;
        if (adjust)
            adjust(setup);
        scene = std::make_unique<starspeed::games::scene3d::director>(std::move(setup));
        std::string why;
        script = loader.scenes3d()->play(name, args, why);
        EXPECT_TRUE(script) << why;
    }
    /// Runs it until it ends or `ticks` have gone: whether it ended.
    bool run(int ticks) {
        using state = starspeed::games::scene3d::scene_script::state;
        for (int i = 0; i < ticks; ++i) {
            if (scene->due()) {
                resumed_at.push_back(scene->tick());
                last = script->resume(*scene);
                if (last != state::waiting || scene->finished()) {
                    if (last != state::failed)
                        script->ended(*scene);
                    return true;
                }
            }
            scene->settle();
            scene->advance();
        }
        return false;
    }
};

TEST_F(lua_mods, play_a_scene_a_tick_at_a_time_resumed_at_exactly_its_waits) {
    ASSERT_TRUE(load_experimental(R"(
        local ss = starspeed
        ss.scene3d("flyby", { set = false, seed = 4 }, function(s, args)
            local tug = s.spawn({ id = "tug", model = "ships:tug", owner = "player", at = { 0, -100, 0 } })
            tug:move({ to = { 0, 100, 0 }, ticks = 20, ease = "out" })
            print("began", s.tick(), args.title)
            s.wait(10)
            print("then", s.tick())
            s.wait_for(tug)
            print("moved", s.tick())
            local ok, why = pcall(s.wait, 5)
            print("in pcall", ok, s.tick())
            print("random", s.random(100), s.random(100))
        end))"));
    scene_run run(*loader_, "flyby", R"({"title": "HOME"})");
    ASSERT_TRUE(run.script);
    ASSERT_TRUE(run.run(100));
    EXPECT_EQ(run.last, starspeed::games::scene3d::scene_script::state::finished);
    EXPECT_EQ(run.resumed_at, (std::vector<std::int64_t>{0, 10, 20, 25}));
    ASSERT_GE(log_.size(), 5u);
    EXPECT_EQ(log_[0], "m: began\t0\tHOME");
    EXPECT_EQ(log_[1], "m: then\t10");
    EXPECT_EQ(log_[2], "m: moved\t20");
    EXPECT_EQ(log_[3], "m: in pcall\ttrue\t25");
    // (The scene's own numbers: the same for the same seed, and none of the game's drawn.)
    const auto first = log_[4];
    EXPECT_EQ(stream_.state(), 5u);
    log_.clear();
    scene_run again(*loader_, "flyby", R"({"title": "HOME"})");
    ASSERT_TRUE(again.run(100));
    ASSERT_GE(log_.size(), 5u);
    EXPECT_EQ(log_[4], first);
    EXPECT_EQ(again.scene->bodies().at(again.scene->bodies().slot_of("tug")).y, 100 * 256);
    EXPECT_EQ(loader_->mod("m")->live_threads(), 0u);
}

TEST_F(lua_mods, a_scene_makes_cameras_that_move_blends_between_them_and_shakes_them) {
    ASSERT_TRUE(load_experimental(R"(
        local ss = starspeed
        ss.scene3d("cameras", { set = false }, function(s)
            local tug = s.spawn({ id = "tug", model = "ships:tug", owner = "player" })
            local mark = s.spawn({ id = "mark", model = "ships:mark", at = { 2000, 3000, 0 } })
            local round = s.new_camera({ id = "round", of = tug, at = { 0, -900, 200 },
                                         motion = { kind = "orbit", degrees_per_second = 30 } })
            local both = s.new_camera({ id = "both", of = "tug", target = mark, at = { 0, -900, 200 },
                                        frame = "ship_and_target" })
            local watch = s.new_camera({ id = "watch", at = { -4000, 0, 0 }, look = mark })
            s.view(round)
            s.wait(5)
            s.view(watch, { blend = 20, ease = "out" })
            s.shake(180, 30)
            print("blend", pcall(s.view, both, { blend = -1 }))
            print("ease", pcall(s.view, both, { ease = "bounce" }))
            print("hud", pcall(s.view, both, { hud = "none" }))
            print("shake", pcall(s.shake, 300, 10))
            print("chase", pcall(s.new_camera, { id = "loose", at = { 0, 0, 0 }, motion = { kind = "chase" } }))
            print("look", pcall(s.new_camera, { id = "lost", at = { 0, 0, 0 }, look = "nobody" }))
            s.wait(30)
        end))"));
    scene_run run(*loader_, "cameras");
    ASSERT_TRUE(run.script);
    ASSERT_FALSE(run.run(5));
    EXPECT_EQ(run.scene->viewing(), run.scene->camera_of("round"));
    ASSERT_FALSE(run.run(1));
    EXPECT_TRUE(run.scene->blending());
    EXPECT_GT(run.scene->blow(run.scene->tick()), 0);
    ASSERT_TRUE(run.run(40));
    EXPECT_EQ(run.last, starspeed::games::scene3d::scene_script::state::finished);
    EXPECT_FALSE(run.scene->blending());
    EXPECT_EQ(run.scene->viewing(), run.scene->camera_of("watch"));
    const auto said = [&](const std::string& head, const std::string& words) {
        return std::ranges::any_of(log_, [&](const std::string& line) {
            return line.starts_with("m: " + head + "\tfalse") &&
                   line.find(words) != std::string::npos;
        });
    };
    EXPECT_TRUE(said("blend", "'blend' must be a whole number from 0")) << log_.front();
    EXPECT_TRUE(said("ease", "'ease' must be"));
    EXPECT_TRUE(said("hud", "'hud' is a cockpit's: a camera has none"));
    EXPECT_TRUE(said("shake", "a whole number from 0 to 256"));
    EXPECT_TRUE(said("chase", "a \"chase\" camera follows a body: it needs 'of'"));
    EXPECT_TRUE(said("look", "'look' names \"nobody\", which is no body of the scene"));
}

TEST_F(lua_mods, a_scene_cuts_to_cockpits_and_sets_what_their_instruments_show) {
    ASSERT_TRUE(load_experimental(R"(
        local ss = starspeed
        ss.scene3d("seats", { set = false }, function(s)
            local tug = s.spawn({ id = "tug", model = "ships:tug", owner = "player", eye = { 0, 300, 50 } })
            local guard = s.spawn({ id = "guard", model = "ships:hammer", owner = "warden", at = { 0, 4000, 0 } })
            local seat = s.new_cockpit({ id = "seat", of = tug, hud = "plain" })
            local back = s.new_cockpit({ id = "back", of = "guard" })
            print("same", s.cockpit("seat").id)
            s.readings(seat, { speed = 40, throttle = 20, hull = 85, shields = { 70, 40 },
                               fuel = 300, missiles = 4, target = guard, message = "AHEAD",
                               lamps = { true, false } })
            s.readings(seat, { speed = 41, gun_wait = 2147483647, fuel = -5, target_hull = 30,
                               charge = 60, flight_path = { 0, 900, 10 }, label = "FORE",
                               label_dim = true,
                               compass = { bearing = -90, elevation = 20, name = "HARBOUR",
                                           in_sight = true } })
            s.view(seat)
            s.wait(5)
            s.view(back, { hud = "plain" })
            print("blend", pcall(s.view, seat, { blend = 10 }))
            print("ease", pcall(s.view, seat, { ease = "out" }))
            print("layout", pcall(s.view, seat, { hud = "layout" }))
            print("of", pcall(s.new_cockpit, { id = "lost", of = "nobody" }))
            print("ship", pcall(s.new_cockpit, { id = "big", of = tug, layout = "ship" }))
            print("twice", pcall(s.new_cockpit, { id = "seat", of = tug }))
            print("hull", pcall(s.readings, seat, { hull = 101 }))
            print("shields", pcall(s.readings, seat, { shields = { 1 } }))
            print("target", pcall(s.readings, seat, { target = "nobody" }))
            print("lamps", pcall(s.readings, seat, { lamps = { 1 } }))
            print("many", pcall(s.readings, seat, { lamps = { true, true, true, true, true, true,
                true, true, true, true, true, true, true, true, true, true, true } }))
            print("compass", pcall(s.readings, seat, { compass = { bearing = 400 } }))
            print("north", pcall(s.readings, seat, { compass = { north = 1 } }))
            print("path", pcall(s.readings, seat, { flight_path = { 1, 2 } }))
            print("craft", pcall(s.new_cockpit, { id = "hornet", of = tug, layout = "craft" }))
            print("key", pcall(s.readings, seat, { colour = 3 }))
            print("camera", pcall(s.readings, tug, { speed = 1 }))
            print("none", pcall(s.cockpit, "nothing"))
            s.wait(5)
        end))"));
    scene_run run(*loader_, "seats");
    ASSERT_TRUE(run.script);
    ASSERT_FALSE(run.run(5));
    auto& d = *run.scene;
    const int seat = d.cockpit_of("seat");
    ASSERT_GE(seat, 0);
    EXPECT_EQ(d.viewing_cockpit(), seat);
    EXPECT_EQ(d.cockpit_body(), d.bodies().slot_of("tug"));
    EXPECT_EQ(d.shown_hud(), starspeed::games::scene3d::cockpit_record::hud_kind::plain);
    // (Each call changes what it gives, and keeps the rest.)
    const auto& r = *d.readings(seat);
    EXPECT_EQ(r.speed, 41);
    EXPECT_EQ(r.throttle, 20);
    EXPECT_EQ(r.hull, 85);
    EXPECT_EQ(r.shields, (std::array<int, 2>{70, 40}));
    EXPECT_EQ(r.missiles, 4);
    EXPECT_EQ(r.target, "guard");
    EXPECT_EQ(r.message, "AHEAD");
    EXPECT_EQ(r.lamps, (std::vector<bool>{true, false}));
    EXPECT_EQ(r.gun_wait, 2147483647) << "any whole number a reading holds";
    EXPECT_EQ(r.fuel, -5);
    EXPECT_EQ(r.target_hull, 30);
    EXPECT_EQ(r.charge, 60);
    EXPECT_EQ(r.flight_path, (std::array<std::int64_t, 3>{0, 900, 10}));
    EXPECT_EQ(r.label, "FORE");
    EXPECT_TRUE(r.label_dim);
    ASSERT_TRUE(r.compass);
    EXPECT_EQ(r.compass->bearing, -90);
    EXPECT_EQ(r.compass->elevation, 20);
    EXPECT_EQ(r.compass->name, "HARBOUR");
    EXPECT_TRUE(r.compass->in_sight);
    // (The tug's own eye, 300 ahead of its middle.)
    EXPECT_EQ(d.eye().at.y - d.bodies().at(d.bodies().slot_of("tug")).y, 300 * 256);
    ASSERT_TRUE(run.run(20));
    EXPECT_EQ(run.last, starspeed::games::scene3d::scene_script::state::finished);
    EXPECT_EQ(d.viewing_cockpit(), d.cockpit_of("back"));
    EXPECT_EQ(d.shown_hud(), starspeed::games::scene3d::cockpit_record::hud_kind::plain);
    const auto said = [&](const std::string& head, const std::string& words) {
        return std::ranges::any_of(log_, [&](const std::string& line) {
            return line.starts_with("m: " + head + "\tfalse") &&
                   line.find(words) != std::string::npos;
        });
    };
    EXPECT_TRUE(std::ranges::find(log_, "m: same\tseat") != log_.end());
    EXPECT_TRUE(said("blend", "a cockpit is cut to")) << log_.front();
    EXPECT_TRUE(said("ease", "a cockpit is cut to"));
    EXPECT_TRUE(said("layout", "which the cockpit \"seat\" has not"));
    EXPECT_TRUE(said("of", "'of' names \"nobody\", which is no body of the scene"));
    EXPECT_TRUE(said("ship", "the game shows no cockpit layouts"));
    EXPECT_TRUE(said("twice", "there is a cockpit \"seat\" already"));
    EXPECT_TRUE(said("hull", "'hull' must be a whole number from 0 to 100"));
    EXPECT_TRUE(said("shields", "'shields' must be two whole numbers"));
    EXPECT_TRUE(said("target", "'target' names \"nobody\""));
    EXPECT_TRUE(said("lamps", "each of 'lamps' must be true or false"));
    EXPECT_TRUE(said("many", "16 at most, the layouts' technical ceiling"));
    EXPECT_TRUE(said("compass", "'bearing' must be a whole number from -360 to 360"));
    EXPECT_TRUE(said("north", "there is nothing called 'north'"));
    EXPECT_TRUE(said("path", "'flight_path' (the way the body goes, or false) must be three"));
    EXPECT_TRUE(said("craft", "the game shows no cockpit layouts"));
    EXPECT_TRUE(said("key", "there is nothing called 'colour'"));
    EXPECT_TRUE(said("camera", "a cockpit is wanted"));
    EXPECT_TRUE(said("none", "the scene has no cockpit \"nothing\""));
}

TEST_F(lua_mods, a_scene_is_set_in_a_star_system_and_finds_places_from_its_bodies) {
    namespace screens = starspeed::games::screens;
    namespace wide = starspeed::games::combat::wide;
    ASSERT_TRUE(load_experimental(R"(
        local ss = starspeed
        ss.scene3d("arrive", { set = false }, function(s, args)
            print("before", s.has("sys.second"), pcall(s.body, "sys.second"))
            s.system({ at = "trigger", hide = { "sys.world" }, frozen = true })
            print("has", s.has("sys.second"), s.has("sys.sun"), s.has("sys.world"))
            local ark = s.body("sys.second")
            print("move", pcall(ark.move, ark, { to = { 0, 0, 0 }, ticks = 5 }))
            print("remove", pcall(ark.remove, ark))
            print("sky", pcall(s.body, "sys.sun"))
            local tug = s.spawn({ id = "tug", model = "ships:tug", owner = "player",
                                  at = { dock = "sys.second.dock", turn = "dock" } })
            local pod = s.spawn({ id = "pod", model = "ships:pod", at = { of = tug, at = { 0, 50, 0 } } })
            pod:move({ to = { dock = "sys.second.dock", offset = { 0, -600, 0 } }, ticks = 1 })
            tug:move({ to = { of = "sys.world", at = { 0, 0, 0 }, optional = true }, ticks = 10 })
            print("missing", pcall(tug.place, tug, { at = { of = "sys.world" } }))
            print("form", pcall(tug.place, tug, { at = { near = "sys.second" } }))
            local buoy = s.spawn({ id = "buoy", model = "ships:buoy", at = { 9, 9, 9 } })
            print("arrival", pcall(buoy.place, buoy, { at = "sys.arrival" }))
            local round = s.new_camera({ id = "round", of = ark, at = { 0, -9000, 0 }, look_at = { 0, 0, 0 } })
            s.new_camera({ id = "gone", of = "sys.world", at = { 0, 0, 0 }, optional = true })
            print("camera", pcall(s.new_camera, { id = "lost", of = "sys.world", at = { 0, 0, 0 } }))
            s.view(round)
            print("again", pcall(s.system, { at = "here" }))
            s.wait(2)
            print("late", pcall(s.system, { at = "here" }))
            print("name", ss.system_name(0))
        end))"));
    screens::system_look look;
    look.bodies.set = "scenery";
    screens::wide_scenery_bodies::item world;
    world.radius = 6000;
    world.at = {0, 30000 * 256, 0};
    world.facing = wide::identity();
    world.id = "sys.world";
    look.bodies.items.push_back(world);
    auto second = world;
    second.radius = 900;
    second.at = {8000 * 256, 0, 0};
    second.turn_seconds = 20;
    second.ports = {screens::wide_scenery_bodies::item::port_item{}};
    second.ports[0].at = {0, 500, 0};
    second.id = "sys.second";
    look.bodies.items.push_back(second);
    screens::wide_sky_bodies::item sun;
    sun.radius = 1000000;
    sun.at = {std::int64_t{1} << 36, 0, 0};
    sun.facing = wide::identity();
    sun.id = "sys.sun";
    look.sky.items.push_back(sun);
    std::vector<starspeed::games::scene3d::system_record> asked;
    scene_run run(*loader_, "arrive", R"({"system": 2})",
                  [&](starspeed::games::scene3d::director_setup& setup) {
                      setup.scenery_bodies = setup.sky_bodies = 4;
                      setup.system = [&](const starspeed::games::scene3d::system_record& r)
                          -> core::result<screens::system_look> {
                          asked.push_back(r);
                          return look;
                      };
                  });
    ASSERT_TRUE(run.script);
    ASSERT_TRUE(run.script->trigger_system());
    EXPECT_EQ(*run.script->trigger_system(), 2);
    // (The system the scene is played for is a whole number: 3.0 is 3; words or 2.5 are refused.)
    for (const auto& [args, want] :
         std::vector<std::pair<std::string, std::optional<std::int64_t>>>{{R"({"system": 3.0})", 3},
                                                                          {"{}", std::nullopt}}) {
        scene_run other(*loader_, "arrive", args);
        const auto given = other.script->trigger_system();
        ASSERT_TRUE(given) << args;
        EXPECT_EQ(*given, want) << args;
    }
    for (const char* args : {R"({"system": 2.5})", R"({"system": "Harbour"})"}) {
        scene_run other(*loader_, "arrive", args);
        const auto given = other.script->trigger_system();
        ASSERT_FALSE(given) << args;
        EXPECT_NE(given.error().message.find("'system' must be a whole number"), std::string::npos);
    }
    ASSERT_TRUE(run.run(20));
    EXPECT_EQ(run.last, starspeed::games::scene3d::scene_script::state::finished) << log_.back();
    ASSERT_EQ(asked.size(), 1u);
    EXPECT_EQ(asked[0].at, starspeed::games::scene3d::system_record::at_kind::trigger);
    EXPECT_TRUE(asked[0].frozen);
    auto& d = *run.scene;
    EXPECT_TRUE(d.in_system());
    const int ark = d.bodies().slot_of("sys.second");
    ASSERT_GE(ark, 0);
    const auto mark = d.bodies().dock_of(ark);
    ASSERT_TRUE(mark);
    // (Frozen: the mark stays where it was; the tug was put on it, the pod moved 600 behind it.)
    EXPECT_EQ(d.bodies().at(d.bodies().slot_of("tug")), mark->at);
    EXPECT_EQ(d.bodies().at(d.bodies().slot_of("pod")),
              starspeed::games::scene3d::in_axes_of(
                  mark->at, mark->facing, starspeed::games::scene3d::fine_place({0, -600, 0})));
    EXPECT_EQ(d.bodies().at(d.bodies().slot_of("buoy")), starspeed::games::scene3d::vec64{});
    EXPECT_TRUE(d.camera_absent(d.camera_of("gone")));
    const auto said = [&](const std::string& line) {
        return std::ranges::find(log_, "m: " + line) != log_.end();
    };
    const auto refused = [&](const std::string& head, const std::string& words) {
        return std::ranges::any_of(log_, [&](const std::string& line) {
            return line.starts_with("m: " + head + "\tfalse") &&
                   line.find(words) != std::string::npos;
        });
    };
    EXPECT_TRUE(
        refused("before\tfalse", "is a star system's body, and the scene is in no star system"))
        << log_.front();
    EXPECT_TRUE(said("has\ttrue\ttrue\tfalse"));
    EXPECT_TRUE(refused("move", "\"sys.second\" is a body of the star system"));
    EXPECT_TRUE(refused("remove", "\"sys.second\" is a body of the star system"));
    EXPECT_TRUE(refused("sky", "is a body of its star system's sky, too far off"));
    EXPECT_TRUE(refused("missing", "the star system has no body \"sys.world\""));
    EXPECT_TRUE(refused("form", "'at' must be a place"));
    EXPECT_TRUE(said("arrival\ttrue"));
    EXPECT_TRUE(refused("camera", "the star system has no body \"sys.world\""));
    EXPECT_TRUE(refused("again", "the scene is set in a star system already"));
    EXPECT_TRUE(refused("late", "a scene is set in a star system before its first wait"));
    EXPECT_TRUE(said("name\tnil"));
}

TEST_F(lua_mods, a_scene_strikes_blows_fires_shots_and_beams_and_blows_bodies_up) {
    ASSERT_TRUE(load_experimental(R"(
        local ss = starspeed
        ss.scene3d("strike", { set = false }, function(s)
            local tug = s.spawn({ id = "tug", model = "ships:tug", owner = "player" })
            local raider = s.spawn({ id = "raider", model = "ships:raider", owner = "warden",
                                     at = { 0, 7000, 0 } })
            s.hit({ body = tug, from = raider, weapon = "missile", damage = 30 })
            s.flash({ body = "raider", ticks = 10, shield = true })
            s.beam({ from = raider, to = tug, ticks = 5 })
            tug:glow(60)
            tug:lights(3)
            local way = s.shoot({ from = tug, to = raider, speed = 7000, effect = "blast" })
            print("way", way)
            s.wait(way)
            print("raider", s.has("raider"), s.tick())
            s.blast({ at = { 0, 0, 100 }, radius = 30, sound = false })
            print("body", pcall(s.hit, { result = "hull" }))
            print("weapon", pcall(s.hit, { body = tug, weapon = "axe" }))
            print("both", pcall(s.blast, { body = tug, at = { 0, 0, 0 } }))
            print("radius", pcall(s.blast, { at = { 0, 0, 0 } }))
            print("beam", pcall(s.beam, { from = tug, to = tug, ticks = 3 }))
            print("speed", pcall(s.shoot, { from = tug, to = { 0, 10, 0 } }))
            print("effect", pcall(s.shoot, { from = tug, to = { 0, 10, 0 }, speed = 5, effect = "boom" }))
            print("glow", pcall(tug.glow, tug, 101))
            print("nobody", pcall(s.flash, { body = "nobody" }))
            print("key", pcall(s.hit, { body = tug, colour = 3 }))
            print("loop", pcall(s.hit, { body = tug, sound = "effect.hum.loop" }))
            s.blast({ body = tug, keep_velocity = true })
            print("tug", s.has("tug"))
            s.wait(1)
        end))"));
    scene_run run(*loader_, "strike", {}, [](starspeed::games::scene3d::director_setup& s) {
        s.cue_loops = [](std::string_view cue) { return cue.ends_with("loop"); };
    });
    ASSERT_TRUE(run.script);
    ASSERT_TRUE(run.run(200));
    EXPECT_EQ(run.last, starspeed::games::scene3d::scene_script::state::finished);
    const auto said = [&](const std::string& line) {
        return std::ranges::find(log_, "m: " + line) != log_.end();
    };
    const auto refused = [&](const std::string& head, const std::string& words) {
        return std::ranges::any_of(log_, [&](const std::string& line) {
            return line.starts_with("m: " + head + "\tfalse") &&
                   line.find(words) != std::string::npos;
        });
    };
    EXPECT_TRUE(said("way\t71")) << log_.front();
    EXPECT_TRUE(said("raider\tfalse\t71")) << "blown up by the shot as it came there";
    EXPECT_TRUE(said("tug\tfalse"));
    EXPECT_TRUE(refused("body", "'body' is needed"));
    EXPECT_TRUE(refused("weapon", "'weapon' must be"));
    EXPECT_TRUE(refused("both", "give 'body' (a body blown up) or 'at'"));
    EXPECT_TRUE(refused("radius", "needs its 'radius'"));
    EXPECT_TRUE(refused("beam", "from one body to another"));
    EXPECT_TRUE(refused("speed", "'speed' is needed"));
    EXPECT_TRUE(refused("effect", "'effect' must be"));
    EXPECT_TRUE(refused("glow", "a whole number from 0 to 100"));
    EXPECT_TRUE(refused("nobody", "the scene has no body \"nobody\""));
    EXPECT_TRUE(refused("key", "there is nothing called 'colour'"));
    EXPECT_TRUE(refused("loop", "plays until it is stopped: play it with s.sound"));
    const auto lines = run.scene->take_log();
    const auto logged = [&](const std::string& words) {
        return std::ranges::any_of(
            lines, [&](const std::string& line) { return line.find(words) != std::string::npos; });
    };
    EXPECT_TRUE(logged("tick 0: hit tug"));
    EXPECT_TRUE(logged("tick 0: beam raider to tug"));
    EXPECT_TRUE(logged("tick 0: shoot in 70 ticks"));
    EXPECT_TRUE(logged("tick 70: blast raider"));
    EXPECT_TRUE(logged("tick 71: blast tug"));
    EXPECT_EQ(stream_.state(), 5u) << "no number of the game's was drawn";
}

TEST_F(lua_mods, a_scene_turns_an_emitter_up_and_throws_a_burst_of_particles) {
    const std::string script = R"(
        local ss = starspeed
        ss.scene3d("leaks", { set = false }, function(s)
            local tug = s.spawn({ id = "tug", model = "ships:tug", owner = "player" })
            print("emit", pcall(tug.emit, tug, "valve", 60))
            print("none", pcall(tug.emit, tug, "hatch", 60))
            print("level", pcall(tug.emit, tug, "valve", 101))
            print("burst", pcall(s.burst, { effect = "sparks", body = tug, offset = { 0, 5, 0 } }))
            print("placed", pcall(s.burst, { effect = "sparks", at = { 0, 5, 0 }, level = 50 }))
            print("kind", pcall(s.burst, { effect = "steam", body = tug }))
            print("steady", pcall(s.burst, { effect = "vapour", body = tug }))
            print("where", pcall(s.burst, { effect = "sparks" }))
            print("what", pcall(s.burst, { body = tug }))
            print("facing", pcall(s.burst, { effect = "sparks", body = tug, facing = { 0, 0, 0 } }))
            print("offset", pcall(s.burst, { effect = "sparks", at = { 0, 0, 0 }, offset = { 1, 0, 0 } }))
            s.wait(1)
        end))";
    const auto said = [&](const std::string& head, const std::string& words) {
        return std::ranges::any_of(log_, [&](const std::string& line) {
            return line.starts_with("m: " + head) && line.find(words) != std::string::npos;
        });
    };
    ASSERT_TRUE(load_experimental(script));
    scene_run run(*loader_, "leaks", {}, [](starspeed::games::scene3d::director_setup& s) {
        s.particles["vapour"].rate = 20;
        s.particles["sparks"].burst = 12;
        starspeed::games::supply::model_emitter valve;
        valve.id = "valve", valve.effect = "vapour", valve.from_damage = 40;
        s.emitters["ships:tug"] = {valve};
    });
    ASSERT_TRUE(run.script);
    ASSERT_TRUE(run.run(10));
    EXPECT_EQ(run.last, starspeed::games::scene3d::scene_script::state::finished);
    EXPECT_TRUE(said("emit\ttrue", ""));
    EXPECT_TRUE(said("none\tfalse", "has no emitter 'hatch'. Its emitters are 'valve'."));
    EXPECT_TRUE(said("level\tfalse", "a whole number from 0 to 100"));
    EXPECT_TRUE(said("burst\ttrue", ""));
    EXPECT_TRUE(said("placed\ttrue", ""));
    EXPECT_TRUE(said("kind\tfalse", "has no kind of particles 'steam'"));
    EXPECT_TRUE(said("steady\tfalse", "has no 'burst' in"));
    EXPECT_TRUE(said("where\tfalse", "give 'body'"));
    EXPECT_TRUE(said("what\tfalse", "'effect' is needed"));
    EXPECT_TRUE(said("facing\tfalse", "must not be all zero"));
    EXPECT_TRUE(said("offset\tfalse", "'offset' goes with 'body'"));
    EXPECT_EQ(stream_.state(), 5u) << "no number of the game's was drawn";
    // A game that has no particles plays the same lines as nothing.
    log_.clear();
    scene_run bare(*loader_, "leaks", {});
    ASSERT_TRUE(bare.script);
    ASSERT_TRUE(bare.run(10));
    EXPECT_TRUE(said("none\ttrue", ""));
    EXPECT_TRUE(said("kind\ttrue", ""));
}

TEST_F(lua_mods, a_scene_sets_the_drives_rush_at_once_or_over_ticks_along_a_body) {
    ASSERT_TRUE(load_experimental(R"(
        local ss = starspeed
        ss.scene3d("drive", { set = false }, function(s)
            local tug = s.spawn({ id = "tug", model = "ships:tug", owner = "player" })
            s.drive(100, { along = tug })
            print("full", s.tick())
            s.wait(10)
            s.drive(0, { ticks = 70, ease = "out" })
            s.wait(35)
            s.drive({ to = 40, ticks = 10, along = false })
            s.drive(40)
            s.drive({ to = 60, along = "tug" })
            print("level", pcall(s.drive, 101))
            print("whole", pcall(s.drive, 2.5))
            print("to", pcall(s.drive, { ticks = 5 }))
            print("key", pcall(s.drive, 50, { to = 3 }))
            print("along", pcall(s.drive, 50, { along = "nobody" }))
            print("kind", pcall(s.drive, 50, { along = 3 }))
            print("ease", pcall(s.drive, 50, { ticks = 3, ease = "slow" }))
            s.wait(1)
        end))"));
    scene_run run(*loader_, "drive");
    ASSERT_TRUE(run.script);
    auto& d = *run.scene;
    std::vector<int> levels;
    for (int t = 0; t < 60 && !run.run(1); ++t)
        levels.push_back(d.drive_level(d.tick() - 1));
    EXPECT_EQ(run.last, starspeed::games::scene3d::scene_script::state::finished);
    ASSERT_GE(levels.size(), 46u);
    EXPECT_EQ(levels[0], 100);
    EXPECT_EQ(levels[10], 100) << "the ramp begins where the rush is";
    for (std::size_t t = 10; t < 44; ++t)
        EXPECT_LE(levels[t + 1], levels[t]) << t;
    EXPECT_GT(levels[44], 0);
    EXPECT_EQ(d.drive_level(d.tick()), 60);
    EXPECT_EQ(d.drive_along(), d.bodies().slot_of("tug"));
    const auto refused = [&](const std::string& head, const std::string& words) {
        return std::ranges::any_of(log_, [&](const std::string& line) {
            return line.starts_with("m: " + head + "\tfalse") &&
                   line.find(words) != std::string::npos;
        });
    };
    EXPECT_TRUE(refused("level", "a whole number from 0 to 100"));
    EXPECT_TRUE(refused("whole", "a whole number from 0 to 100"));
    EXPECT_TRUE(refused("to", "'to' is needed"));
    EXPECT_TRUE(refused("key", "there is nothing called 'to'"));
    EXPECT_TRUE(refused("along", "the scene has no body \"nobody\""));
    EXPECT_TRUE(refused("kind", "'along' must be a body"));
    EXPECT_TRUE(refused("ease", "'ease' must be"));
    const auto lines = d.take_log();
    const auto logged = [&](const std::string& words) {
        return std::ranges::any_of(
            lines, [&](const std::string& line) { return line.find(words) != std::string::npos; });
    };
    EXPECT_TRUE(logged("tick 0: drive 100 along tug"));
    EXPECT_TRUE(logged("tick 10: drive 0 over 70 ticks"));
    EXPECT_TRUE(logged("tick 45: drive 40 over 10 ticks along nothing"));
    EXPECT_EQ(stream_.state(), 5u) << "no number of the game's was drawn";
}

TEST_F(lua_mods, end_a_scene_at_an_error_and_leave_the_mod_on) {
    ASSERT_TRUE(load_experimental(R"(
        local ss = starspeed
        ss.on("game_loaded", function() print("still heard") end)
        ss.scene3d("broken", { set = false, on_end = function() print("no end") end }, function(s)
            s.wait(3)
            local no_body = s.body("none")
        end)
        ss.scene3d("greedy", { set = false }, function(s)
            print(pcall(ss.random, 6))
            ss.random(6)
        end))"));
    scene_run broken(*loader_, "broken");
    ASSERT_TRUE(broken.run(10));
    EXPECT_EQ(broken.last, starspeed::games::scene3d::scene_script::state::failed);
    EXPECT_TRUE(loader_->mod("m")->active());
    // (The game's numbers are not drawn in a scene: the scene has its own.)
    scene_run greedy(*loader_, "greedy");
    ASSERT_TRUE(greedy.run(10));
    EXPECT_EQ(greedy.last, starspeed::games::scene3d::scene_script::state::failed);
    EXPECT_EQ(stream_.state(), 5u);
    publish(hooks::game_loaded{});
    EXPECT_TRUE(loader_->mod("m")->active());
    const auto said = [&](const std::string& words) {
        return std::ranges::any_of(
            log_, [&](const std::string& line) { return line.find(words) != std::string::npos; });
    };
    EXPECT_TRUE(said("the scene has no body \"none\"")) << log_.front();
    EXPECT_TRUE(said("m: false\t") && said("s.random gives the scene's own"));
    EXPECT_TRUE(said("m: still heard"));
    EXPECT_FALSE(said("no end"));
}

TEST_F(lua_mods, run_on_skip_once_as_a_scene_is_skipped_and_on_end_as_one_ends) {
    ASSERT_TRUE(load_experimental(R"(
        local ss = starspeed
        local function note(what) return function(s, args)
            ss.vars.add(what, 1)
            print(what, s.tick(), args.n, pcall(s.wait, 1))
        end end
        ss.scene3d("long", { set = false, on_skip = note("skipped"), on_end = note("ended") },
            function(s) while true do s.wait(7) end end)
        ss.scene3d("short", { set = false, on_skip = note("skipped"), on_end = note("ended") },
            function(s) s.wait(2) s.done() print("never") end))"));
    scene_run run(*loader_, "long", R"({"n": 5})");
    EXPECT_FALSE(run.run(50));
    run.script->skipped(*run.scene);
    EXPECT_EQ(vars_["mod.m.skipped"], 1);
    EXPECT_EQ(vars_.count("mod.m.ended"), 0u);
    ASSERT_EQ(log_.size(), 1u);
    EXPECT_EQ(log_[0].substr(0, 18), "m: skipped\t50\t5\tfa") << log_[0];
    EXPECT_EQ(loader_->mod("m")->live_threads(), 0u);
    scene_run short_one(*loader_, "short", R"({"n": 6})");
    ASSERT_TRUE(short_one.run(50));
    EXPECT_EQ(vars_["mod.m.ended"], 1);
    EXPECT_EQ(vars_["mod.m.skipped"], 1);
    EXPECT_EQ(log_.size(), 2u);
    EXPECT_TRUE(loader_->mod("m")->active());
}

TEST_F(lua_mods, dock_the_ship_or_are_told_why_not) {
    ASSERT_TRUE(load_experimental(R"(
        starspeed.on("game_loaded", function()
            print(starspeed.dock_ship("home.dock"))
            print(starspeed.dock_ship("home.cradle"))
        end))"));
    publish(hooks::game_loaded{});
    ASSERT_EQ(log_.size(), 2u);
    EXPECT_EQ(log_[0], "m: true");
    EXPECT_EQ(log_[1], "m: false\tno such port");
}

TEST_F(lua_mods, are_told_the_port_that_holds_the_ship_or_nil) {
    ASSERT_TRUE(load_experimental(R"(
        starspeed.on("game_loaded", function() print(starspeed.docked_port()) end))"));
    publish(hooks::game_loaded{});
    port_ = "home.dock";
    publish(hooks::game_loaded{});
    ASSERT_EQ(log_.size(), 2u);
    EXPECT_EQ(log_[0], "m: nil");
    EXPECT_EQ(log_[1], "m: home.dock");
}

TEST_F(lua_mods, ask_for_a_scene_as_a_request_once_a_game) {
    ASSERT_TRUE(load_experimental(R"(
        local ss = starspeed
        ss.scene3d("arrival", function(s) end)
        ss.on("game_loaded", function()
            print(ss.play_scene3d("arrival", { system = 3, words = "hi" }))
            print(ss.play_scene3d("arrival", nil, { once = false, place = "before" }))
            print(pcall(ss.play_scene3d, "nothing"))
            print(pcall(ss.play_scene3d, "arrival", nil, { place = "beside" }))
        end))"));
    publish(hooks::game_loaded{});
    const auto& asked = loader_->requests()->openings();
    ASSERT_EQ(asked.size(), 2u);
    EXPECT_EQ(asked[0].what, hooks::script_request::kind::scene3d);
    EXPECT_EQ(asked[0].name, "arrival");
    EXPECT_EQ(nlohmann::json::parse(asked[0].texts.at("arguments")),
              nlohmann::json::parse(R"({"system": 3, "words": "hi"})"));
    EXPECT_EQ(asked[0].numbers.at("once"), 1);
    EXPECT_EQ(asked[1].numbers.at("once"), 0);
    EXPECT_FALSE(asked[1].texts.contains("arguments"));
    EXPECT_EQ(asked[0].mod, "m");
    ASSERT_EQ(log_.size(), 4u);
    EXPECT_NE(log_[2].find("there is no 3D scene 'nothing'"), std::string::npos) << log_[2];
    EXPECT_NE(log_[3].find("'place' must be"), std::string::npos) << log_[3];
    // A game that has seen it begin is not asked for it again.
    vars_["scene3d.arrival.seen"] = 1;
    log_.clear();
    publish(hooks::game_loaded{});
    EXPECT_EQ(log_[0], "m: false");
    EXPECT_EQ(log_[1], "m: true");
}

TEST_F(lua_mods, have_what_they_ask_for_past_the_ceiling_dropped) {
    ASSERT_TRUE(load_experimental(R"(
        starspeed.on("game_loaded", function()
            for i = 1, 1500 do starspeed.ship_move(i) starspeed.music("stop") end
        end))"));
    publish(hooks::game_loaded{});
    auto& requests = *loader_->requests();
    EXPECT_EQ(requests.openings().size(), hooks::script_requests::most_waiting);
    EXPECT_EQ(requests.openings().front().system, 1) << "those asked for first are kept";
    EXPECT_EQ(requests.take_presentation().size(), hooks::script_requests::most_waiting);
    requests.drop_openings();
    publish(hooks::game_loaded{});
    EXPECT_EQ(requests.openings().size(), hooks::script_requests::most_waiting);
}

TEST_F(lua_mods, place_the_programs_arrival_at_each_arrival_at_home) {
    ASSERT_TRUE(load_experimental(R"(
        local arrival = require("starspeed.arrival")
        print(arrival.use({ name = "home" }))
        print(pcall(arrival.use, { name = "home" })))"));
    // (Registered once: a second scene of the name is refused.)
    ASSERT_EQ(log_.size(), 2u);
    EXPECT_EQ(log_[0], "m: home");
    EXPECT_NE(log_[1].find("registered already"), std::string::npos) << log_[1];
    // Not at an arrival elsewhere, nor at one at no system.
    publish(hooks::arrived{4, 2, false, false});
    publish(hooks::arrived{-1, 1, true, true});
    EXPECT_TRUE(loader_->requests()->openings().empty());
    // At home: before what the arrival leads to; instead of the docking movie where there is one;
    // each time.
    publish(hooks::arrived{3, 1, true, false});
    publish(hooks::arrived{3, 1, true, true});
    const auto& asked = loader_->requests()->openings();
    ASSERT_EQ(asked.size(), 2u);
    for (const auto& a : asked) {
        EXPECT_EQ(a.what, hooks::script_request::kind::scene3d);
        EXPECT_EQ(a.name, "home");
        EXPECT_EQ(a.numbers.at("once"), 0);
        EXPECT_EQ(nlohmann::json::parse(a.texts.at("arguments")),
                  nlohmann::json::parse(R"({"system": 3})"));
    }
    EXPECT_EQ(asked[0].place, "before");
    EXPECT_EQ(asked[1].place, "instead");
    // A game without the ship's model keeps its movie, and its arrival as it is.
    models_.clear();
    publish(hooks::arrived{3, 1, true, true});
    EXPECT_EQ(loader_->requests()->openings().size(), 2u);
    EXPECT_EQ(log_.size(), 2u) << "and nothing is said of it";
}

TEST_F(lua_mods, ask_whether_the_game_has_a_model_and_a_sound) {
    data_.cues = {};
    ASSERT_TRUE(load_experimental(R"(
        local ss = starspeed
        ss.on("game_loaded", function()
            print(ss.has_model("ships:1"), ss.has_model("ships:9"), ss.has_sound("effect.none"))
        end))"));
    publish(hooks::game_loaded{});
    EXPECT_EQ(log_, (std::vector<std::string>{"m: true\tfalse\tfalse"}));
}

TEST_F(lua_mods, take_the_programs_arrival_as_they_ask_for_it) {
    ASSERT_TRUE(load_experimental(R"(
        local arrival = require("starspeed.arrival")
        arrival.use({ name = "kept", play = false })
        arrival.use({ name = "after", once = true, place = "after" }))"));
    publish(hooks::arrived{3, 1, true, false});
    const auto& asked = loader_->requests()->openings();
    ASSERT_EQ(asked.size(), 1u) << "the scene kept back is placed at nothing";
    EXPECT_EQ(asked[0].name, "after");
    EXPECT_EQ(asked[0].place, "after");
    EXPECT_EQ(asked[0].numbers.at("once"), 1);
}

TEST_F(lua_mods, register_scenes_in_their_main_chunk_by_names_no_other_has) {
    const std::vector<std::pair<std::string, std::string>> refused{
        {"starspeed.scene3d('Big', function() end)", "is no name of a 3D scene"},
        {"starspeed.scene3d('a', { skip = 'never' }, function() end)", "'skip' must be"},
        {"starspeed.scene3d('a', { colour = 1 }, function() end)", "nothing called 'colour'"},
        {"starspeed.scene3d('a', { on_skip = 3 }, function() end)", "'on_skip' must be a function"},
        {"starspeed.scene3d('a', function() end) starspeed.scene3d('a', function() end)",
         "registered already (by mod m)"},
        {"starspeed.play_scene3d('a')", "not for the mod's main chunk"},
    };
    for (const auto& [source, words] : refused) {
        data_.cues = {};
        const auto loaded = load_experimental(source);
        ASSERT_FALSE(loaded) << source;
        EXPECT_NE(loaded.error().message.find(words), std::string::npos) << source << "\n"
                                                                         << loaded.error().message;
    }
    // Outside its main chunk, and outside a scene, nothing of a scene's is called.
    ASSERT_TRUE(load_experimental(R"(
        local ss = starspeed
        local kept
        ss.scene3d("a", { set = false }, function(s) kept = s end)
        ss.on("game_loaded", function()
            print(pcall(ss.scene3d, "b", function() end))
            print(pcall(kept.wait, 3))
        end))"));
    scene_run run(*loader_, "a");
    ASSERT_TRUE(run.run(5));
    log_.clear();
    publish(hooks::game_loaded{});
    ASSERT_EQ(log_.size(), 2u);
    EXPECT_NE(log_[0].find("for the mod's main chunk"), std::string::npos) << log_[0];
    EXPECT_NE(log_[1].find("is for the function of a 3D scene that is playing"), std::string::npos)
        << log_[1];
}

TEST_F(lua_mods, use_handles_of_their_own_scene_only_and_refuse_bad_arguments_with_the_line) {
    ASSERT_TRUE(load_experimental(R"(
        local ss = starspeed
        local old
        ss.scene3d("one", { set = false }, function(s)
            old = s.spawn({ id = "tug", model = "ships:1" })
        end)
        ss.scene3d("two", { set = false }, function(s)
            s.spawn({ id = "tug", model = "ships:1" })
            print(pcall(function() old:hide() end))
            print(pcall(s.caption, { text = "x", colour = 300 }))
            print(pcall(s.caption, { words = "x" }))
            print(pcall(s.spawn, { id = "b", model = "ships" }))
            print(pcall(s.view, "wide"))
            print(s.sound("no.such.cue"), s.sound("no.such.cue"))
        end))"));
    scene_run one(*loader_, "one");
    ASSERT_TRUE(one.run(3));
    scene_run two(*loader_, "two");
    ASSERT_TRUE(two.run(3));
    ASSERT_GE(log_.size(), 6u);
    EXPECT_NE(log_[0].find("the body is of another 3D scene"), std::string::npos) << log_[0];
    EXPECT_NE(log_[0].find("m/main.lua:"), std::string::npos) << log_[0];
    EXPECT_NE(log_[1].find("'colour' must be a colour"), std::string::npos);
    EXPECT_NE(log_[2].find("there is nothing called 'words'"), std::string::npos);
    EXPECT_NE(log_[3].find("'model' must be"), std::string::npos) << log_[3];
    EXPECT_NE(log_[4].find("a camera or a cockpit is wanted"), std::string::npos) << log_[4];
    // (A sound the game has not plays nothing: the log says so, once.)
    EXPECT_NE(log_[5].find("no sound called 'no.such.cue'"), std::string::npos) << log_[5];
    ASSERT_EQ(log_.size(), 7u);
    EXPECT_EQ(log_[6], "m: 1\t2");
}

TEST_F(lua_mods, free_the_scene_names_of_a_mod_whose_loading_failed) {
    file("broken", "main.lua", "starspeed.scene3d('arrival', function() end) error('no more')");
    file("fixed", "main.lua", "starspeed.scene3d('arrival', { set = false }, function() end)");
    auto broken = found("broken"), fixed = found("fixed");
    broken.manifest.experimental = fixed.manifest.experimental = true;
    ASSERT_FALSE(load({broken}));
    EXPECT_TRUE(loader_->scenes3d()->names().empty());
    std::string why;
    EXPECT_FALSE(loader_->scenes3d()->play("arrival", "", why));
    EXPECT_NE(why.find("no script registered a 3D scene called 'arrival'"), std::string::npos);
}

TEST_F(lua_mods, take_a_scene_name_freed_by_a_mod_that_failed_before_them) {
    file("broken", "main.lua", "starspeed.scene3d('arrival', function() end) error('no more')");
    file("fixed", "main.lua", "starspeed.scene3d('arrival', { set = false }, function() end)");
    auto broken = found("broken"), fixed = found("fixed");
    broken.manifest.experimental = fixed.manifest.experimental = true;
    lua_sources sources;
    sources.stream = stream_;
    sources.make_host = [this](ext::context& c) -> std::unique_ptr<hooks::mod_host> {
        return std::make_unique<listening_host>(c, actions_);
    };
    sources.data = &data_;
    sources.log = [this](std::string_view, std::string_view line) { log_.emplace_back(line); };
    sources.parts.assign(starspeed::games::builtin_script_parts().begin(),
                         starspeed::games::builtin_script_parts().end());
    sources.worlds.assign(starspeed::games::builtin_script_worlds().begin(),
                          starspeed::games::builtin_script_worlds().end());
    loader_ = std::make_shared<lua_mod_loader>(std::move(sources),
                                               std::vector<ext::found_mod>{broken, fixed});
    // (Each loaded by itself, as the loader is asked to by the modules' loader.)
    EXPECT_FALSE(loader_->load(broken.manifest, context_));
    const auto taken = loader_->load(fixed.manifest, context_);
    ASSERT_TRUE(taken) << taken.error().message;
    EXPECT_EQ(loader_->scenes3d()->names(), std::vector<std::string>{"arrival"});
}

TEST_F(lua_mods, let_the_games_own_script_alone_write_any_variable) {
    file("pack", "main.lua", R"(
        local ss = starspeed
        ss.on("game_loaded", function()
            ss.vars.set_any("story.met", 2)
            ss.vars.add_any("story.met", 3)
            ss.vars.set("own", 1)
        end))");
    file("other", "main.lua", R"(
        local ss = starspeed
        ss.on("game_loaded", function() print(pcall(ss.vars.set_any, "story.met", 9)) end))");
    auto pack = found("pack");
    pack.own_script = true;
    pack.manifest.experimental = true;
    auto other = found("other");
    other.manifest.experimental = true;
    ASSERT_TRUE(load({pack, other}));
    publish(hooks::game_loaded{});
    EXPECT_EQ(vars_.at("story.met"), 5);
    EXPECT_EQ(vars_.at("mod.pack.own"), 1);
    ASSERT_EQ(log_.size(), 1u);
    EXPECT_NE(log_[0].find("is for the game's own script"), std::string::npos) << log_[0];
}

TEST_F(lua_mods, let_the_games_own_script_keep_text_in_a_variable_and_numbers_as_numbers) {
    // set_any takes a whole number or a text: a string is text, whatever it looks like ("12" is
    // the text "12"); a fraction, a boolean or a table is refused, and the variable is left as it
    // was. A name holds one or the other: setting the one takes the other away.
    file("pack", "main.lua", R"(
        local ss = starspeed
        ss.on("game_loaded", function()
            ss.vars.set_any("story.rival", 4)
            ss.vars.set_any("story.rival", "Corvane")
            print("rival", ss.vars.get("story.rival"), math.type(ss.vars.get("story.rival")))
            ss.vars.set_any("story.n1", "12")
            print("n1", type(ss.vars.get("story.n1")))
            ss.vars.set_any("story.n2", 3.0)
            ss.vars.set_any("story.cafe", "caf\u{E9}")
            ss.vars.set_any("story.empty", "")
            print(pcall(ss.vars.set_any, "story.n2", 2.5))
            print(pcall(ss.vars.set_any, "story.n2", true))
            print(pcall(ss.vars.set_any, "story.n2", {}))
            print(pcall(ss.vars.add_any, "story.rival", 1))
            print(pcall(ss.vars.add_any, "story.n2", "1"))
            ss.vars.set_any("story.was_text", "x")
            ss.vars.set_any("story.was_text", 7)
            print("was_text", ss.vars.add_any("story.was_text", 1))
            print("unset", ss.vars.get("story.none"))
        end))");
    auto pack = found("pack");
    pack.own_script = true;
    pack.manifest.experimental = true;
    ASSERT_TRUE(load({pack}));
    publish(hooks::game_loaded{});
    std::string said;
    for (const auto& line : log_)
        said += line + "\n";
    EXPECT_EQ(texts_.at("story.rival"), "Corvane");
    EXPECT_FALSE(vars_.contains("story.rival"));
    EXPECT_EQ(texts_.at("story.n1"), "12");
    EXPECT_FALSE(vars_.contains("story.n1"));
    EXPECT_EQ(vars_.at("story.n2"), 3);
    EXPECT_EQ(texts_.at("story.cafe"), "caf\xC3\xA9");
    EXPECT_EQ(texts_.at("story.empty"), "");
    EXPECT_EQ(vars_.at("story.was_text"), 8);
    EXPECT_FALSE(texts_.contains("story.was_text"));
    EXPECT_NE(said.find("rival\tCorvane\tnil"), std::string::npos) << said;
    EXPECT_NE(said.find("n1\tstring"), std::string::npos) << said;
    EXPECT_NE(said.find("number has no integer representation"), std::string::npos) << said;
    EXPECT_NE(said.find("number or string expected, got boolean"), std::string::npos) << said;
    EXPECT_NE(said.find("number or string expected, got table"), std::string::npos) << said;
    EXPECT_NE(said.find("'story.rival' holds text, and text is not added to"), std::string::npos)
        << said;
    EXPECT_NE(said.find("number expected, got string"), std::string::npos) << said;
    EXPECT_NE(said.find("unset\t0"), std::string::npos) << said;
}

TEST_F(lua_mods, refuse_a_variables_text_past_its_ceilings_or_not_utf8) {
    // A text is UTF-8 of 4000 letters and 16000 bytes at the most; 4096 variables hold text at
    // once, of 1 MiB all together. What is refused leaves the variable as it was.
    file("pack", "main.lua", R"(
        local ss = starspeed
        ss.on("game_loaded", function()
            ss.vars.set_any("story.long", string.rep("a", 4000))
            print("long", pcall(ss.vars.set_any, "story.long", string.rep("a", 4001)))
            print("wide", pcall(ss.vars.set_any, "story.wide", string.rep("\u{1F600}", 4000)))
            print("bad", pcall(ss.vars.set_any, "story.bad", "a\xFFb"))
            print("half", pcall(ss.vars.set_any, "story.half", "\xE2\x82"))
            print("surrogate", pcall(ss.vars.set_any, "story.s", "\xED\xA0\x80"))
            -- (two are held: 4094 more make 4096)
            for i = 1, 4094 do ss.vars.set_any("story.many." .. i, "") end
            print("count", pcall(ss.vars.set_any, "story.one_more", "x"))
            ss.vars.set_any("story.many.1", "now set again")
        end))");
    auto pack = found("pack");
    pack.own_script = true;
    pack.manifest.experimental = true;
    ASSERT_TRUE(load({pack}));
    publish(hooks::game_loaded{});
    std::string said;
    for (const auto& line : log_)
        said += line + "\n";
    EXPECT_EQ(texts_.at("story.long").size(), 4000u);
    EXPECT_EQ(texts_.at("story.wide").size(), 16000u);
    EXPECT_EQ(texts_.size(), 4096u);
    EXPECT_EQ(texts_.at("story.many.1"), "now set again");
    EXPECT_FALSE(texts_.contains("story.bad") || texts_.contains("story.half") ||
                 texts_.contains("story.s") || texts_.contains("story.one_more"));
    EXPECT_NE(said.find("long\tfalse\t"), std::string::npos) << said;
    EXPECT_NE(said.find("is at most 4000 letters and 16000 bytes"), std::string::npos) << said;
    EXPECT_NE(said.find("wide\ttrue"), std::string::npos) << said;
    EXPECT_NE(said.find("bad\tfalse"), std::string::npos) << said;
    EXPECT_NE(said.find("half\tfalse"), std::string::npos) << said;
    EXPECT_NE(said.find("surrogate\tfalse"), std::string::npos) << said;
    EXPECT_NE(said.find("must be UTF-8"), std::string::npos) << said;
    EXPECT_NE(said.find("4096 variables of text at the most"), std::string::npos) << said;
}

TEST_F(lua_mods, refuse_more_than_a_mib_of_text_in_the_variables_all_together) {
    file("pack", "main.lua", R"(
        local ss = starspeed
        ss.on("game_loaded", function()
            local full = string.rep("\u{1F600}", 4000)
            for i = 1, 65 do ss.vars.set_any("story.t" .. i, full) end
            print("over", pcall(ss.vars.set_any, "story.t66", full))
            print("same", pcall(ss.vars.set_any, "story.t1", full))
        end))");
    auto pack = found("pack");
    pack.own_script = true;
    pack.manifest.experimental = true;
    ASSERT_TRUE(load({pack}));
    publish(hooks::game_loaded{});
    std::string said;
    for (const auto& line : log_)
        said += line + "\n";
    // (65 of 16000 bytes is 1040000, under 1048576; one more is past it, and one set again in
    // place of itself is not.)
    EXPECT_EQ(texts_.size(), 65u);
    EXPECT_NE(said.find("over\tfalse"), std::string::npos) << said;
    EXPECT_NE(said.find("1 MiB at the most, their names and texts all together"), std::string::npos)
        << said;
    EXPECT_NE(said.find("same\ttrue"), std::string::npos) << said;
}

TEST_F(lua_mods, refuse_text_for_a_variable_the_program_keeps_as_a_number) {
    file("pack", "main.lua", R"(
        local ss = starspeed
        ss.on("game_loaded", function()
            for _, name in ipairs({"species.2.met", "system.0.visited", "score.total",
                                   "chart.selected", "room.wheel.pulls", "hostile"}) do
                print(name, pcall(ss.vars.set_any, name, "x"))
            end
        end))");
    auto pack = found("pack");
    pack.own_script = true;
    pack.manifest.experimental = true;
    ASSERT_TRUE(load({pack}));
    publish(hooks::game_loaded{});
    std::string said;
    for (const auto& line : log_)
        said += line + "\n";
    EXPECT_TRUE(texts_.empty());
    for (const char* name :
         {"species.2.met", "system.0.visited", "score.total", "chart.selected", "room.wheel.pulls"})
        EXPECT_NE(said.find(std::string(name) + "\tfalse"), std::string::npos) << said;
    EXPECT_NE(said.find("is a variable the program keeps as a whole number"), std::string::npos)
        << said;
}

TEST_F(lua_mods, keep_a_mods_own_variables_numbers_as_vars_set_always_took_them) {
    // vars.set and vars.add are settled: a number, or a string Lua reads as one; text a mod keeps
    // in its store. vars.set takes away a text the game's own script left on the name.
    file("pack", "main.lua", R"(
        local ss = starspeed
        ss.on("game_loaded", function()
            ss.vars.set("n1", "12")
            print(pcall(ss.vars.set, "own", "words"))
            ss.vars.set_any("mod.pack.was", "text")
            print(pcall(ss.vars.add, "was", 1))
            ss.vars.set("was", 2)
        end))");
    auto pack = found("pack");
    pack.own_script = true;
    pack.manifest.experimental = true;
    ASSERT_TRUE(load({pack}));
    publish(hooks::game_loaded{});
    std::string said;
    for (const auto& line : log_)
        said += line + "\n";
    EXPECT_EQ(vars_.at("mod.pack.n1"), 12);
    EXPECT_FALSE(vars_.contains("mod.pack.own") || texts_.contains("mod.pack.own"));
    EXPECT_NE(said.find("number expected, got string"), std::string::npos) << said;
    EXPECT_NE(said.find("'mod.pack.was' holds text"), std::string::npos) << said;
    EXPECT_EQ(vars_.at("mod.pack.was"), 2);
    EXPECT_FALSE(texts_.contains("mod.pack.was"));
}

// The examples that change a rule or the ships, as a player would copy them.
std::vector<ext::found_mod> example(const fs::path& root, const std::string& id) {
    fs::create_directories(root);
    fs::copy(fs::path(STARSPEED_SOURCE_DIR) / "mods/examples" / id, root / id,
             fs::copy_options::recursive);
    std::ifstream toml(root / id / "mod.toml", std::ios::binary);
    const auto manifest =
        ext::parse_manifest(std::string(std::istreambuf_iterator<char>(toml), {}));
    EXPECT_TRUE(manifest) << manifest.error().message;
    return {{manifest ? *manifest : ext::mod_manifest{}, root / id}};
}

TEST_F(lua_rules, the_trade_example_holds_back_each_species_first_trade) {
    playing_ = true;
    ASSERT_TRUE(load(example(root_, "second-visit-trade")));
    EXPECT_EQ(act("trade").follow_up, "");
    EXPECT_TRUE(asked_.log.empty());
    act("trade");
    act("known");
    EXPECT_EQ(asked_.log, (std::vector<std::string>{"action trade ", "action known "}));
    EXPECT_EQ(vars_["mod.second-visit-trade.asked.2"], 2);
    EXPECT_FALSE(switched_off()) << log_.back();
    EXPECT_TRUE(log_.empty());
}

TEST_F(lua_travel, the_quiet_space_example_calls_off_meetings_in_deep_space) {
    // (Under it, a mod that has every meeting found out in deep space.)
    file("deep", "main.lua",
         "starspeed.override('travel.roll_encounter', function(base, w) local met = base(w) "
         "met.level = 3 return met end)");
    auto mods = example(root_, "quiet-space");
    mods.insert(mods.begin(), found("deep"));
    ASSERT_TRUE(load(mods));
    int met = 0;
    for (int i = 0; i < 40; ++i) {
        forced_ = 0;
        met += meet().species == 2;
    }
    EXPECT_GT(met, 0);
    EXPECT_LT(met, 40);
    // A species that has set out to find the ship finds it: called off, it would be forgotten.
    for (int i = 0; i < 40; ++i) {
        forced_ = 2;
        EXPECT_EQ(meet().species, 2);
    }
    EXPECT_TRUE(log_.empty()) << log_.back();
}

TEST_F(lua_species, the_wary_fel_example_turns_a_near_ship_away) {
    traits_.fight = "fel";
    ASSERT_TRUE(load(example(root_, "wary-fel")));
    const auto made = species(3);
    ASSERT_TRUE(made);
    const int n = world_.allocate();
    auto& ship = world_.objects[static_cast<std::size_t>(n)];
    ship.set_state(0x205);
    ship.y = 200;
    ship.heading = 0x8000; // (facing the player's ship)
    ship.top_speed = 90;
    made->dos()->think(world_, n, {});
    EXPECT_EQ(ship.want_yaw, -0x8000);
    EXPECT_EQ(ship.speed, 90);
    ship.y = 5000, ship.want_yaw = 7, ship.speed = 1;
    made->dos()->think(world_, n, {});
    EXPECT_EQ(ship.want_yaw, 7);
    EXPECT_EQ(ship.speed, 1);
    EXPECT_FALSE(switched_off()) << log_.back();
}

} // namespace

namespace guide {

/// The text of a page of the modding guide.
std::string text(const std::string& path) {
    std::ifstream in(std::filesystem::path(STARSPEED_SOURCE_DIR) / "docs/modding" / path,
                     std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), {});
}

/// The part of a page from `start` up to `end` (empty: there is no such part).
std::string part(const std::string& page, const std::string& start, const std::string& end) {
    const auto from = page.find(start);
    if (from == std::string::npos)
        return {};
    const auto to = page.find(end, from + start.size());
    return page.substr(from, to == std::string::npos ? to : to - from);
}

/// The names written as code in `words`, each without what follows it in brackets.
void names_in(const std::string& words, std::set<std::string>& names) {
    static const std::regex code("`([a-z][a-z0-9_.]*)[^`]*`");
    for (std::sregex_iterator it(words.begin(), words.end(), code), none; it != none; ++it)
        names.insert((*it)[1].str());
}

/// The names in the first column of the first table under `heading`.
std::set<std::string> table(const std::string& page, const std::string& heading) {
    std::set<std::string> names;
    std::istringstream lines(part(page, heading, "\n## "));
    bool in_table = false;
    for (std::string line; std::getline(lines, line);) {
        if (!line.starts_with("|")) {
            if (in_table)
                break;
            continue;
        }
        in_table = true;
        names_in(line.substr(1, line.find('|', 1) - 1), names);
    }
    return names;
}

/// The names in the first column of the first table under each `heading` of the page.
std::set<std::string> every_table(const std::string& page, const std::string& heading) {
    std::set<std::string> names;
    for (auto at = page.find(heading); at != std::string::npos; at = page.find(heading, at + 1)) {
        const auto found = table(page.substr(at), heading);
        names.insert(found.begin(), found.end());
    }
    return names;
}

std::set<std::string> both(std::set<std::string> a, const std::set<std::string>& b) {
    a.insert(b.begin(), b.end());
    return a;
}

std::set<std::string> set_of(const std::vector<std::string_view>& names) {
    return {names.begin(), names.end()};
}

} // namespace guide

TEST_F(lua_mods, a_script_reads_the_packs_own_data_as_tables_of_its_own) {
    files_["data/fees/harbour.json"] =
        R"({"fee": 12, "share": 0.5, "none": null, "#5": "five", "errands": [{"to": "ash"}, {"to": "sun"}]})";
    const auto loaded = load_experimental(R"(
        local ss = starspeed
        local one, other = ss.data("fees/harbour"), ss.data("fees/harbour")
        assert(one.fee == 12 and math.type(one.fee) == "integer" and one.share == 0.5)
        assert(one.none == nil and one["#5"] == "five" and one[5] == nil)
        assert(#one.errands == 2 and one.errands[2].to == "sun")
        one.fee, one.errands[1].to = 99, "elsewhere"
        assert(other.fee == 12 and other.errands[1].to == "ash")
        assert(ss.data("fees/harbour").fee == 12)
    )");
    EXPECT_TRUE(loaded) << loaded.error().message;
    EXPECT_EQ(files_read_, 1);
}

TEST_F(lua_mods, data_that_cannot_be_read_is_an_error_that_says_why) {
    files_["data/torn.json"] = "{\"fee\": }";
    files_["data/single.json"] = "12";
    files_["data/deep.json"] = std::string(65, '[') + std::string(65, ']');
    files_["data/just.json"] = std::string(64, '[') + std::string(64, ']');
    files_["data/fee.schema.json"] = "{}";
    files_["secret.json"] = "{}";
    const auto loaded = load_experimental(R"(
        local function why(name)
            local fine, said = pcall(starspeed.data, name)
            assert(not fine, tostring(name))
            return said
        end
        local function says(name, words) assert(why(name):find(words, 1, true), why(name)) end
        says("torn", "data/torn.json is not JSON")
        says("single", "data/single.json holds the single value 12")
        says("deep", "more than 64 deep")
        says("missing", "has no file data/missing.json")
        for _, name in ipairs({ "../secret", "fees/../../secret", "/secret", "", "a//b", "fees/", ".hidden", "a\\b",
                                "fee.schema", "a\0b" }) do
            says(name, "is not the name of a data file")
        end
        says(12, "takes the name of a data file")
        local deepest = starspeed.data("just")
        for _ = 1, 63 do deepest = deepest[1] end
        assert(type(deepest) == "table" and #deepest == 0)
    )");
    EXPECT_TRUE(loaded) << loaded.error().message;
}

TEST(modding_guide, lists_the_rules_the_events_and_the_fight_as_the_program_has_them) {
    const auto stable = guide::text("README.md"), unsettled = guide::text("experimental/README.md");
    EXPECT_EQ(guide::table(stable, "### Overriding rules"),
              guide::set_of(starspeed::games::script::override_names()));
    EXPECT_EQ(guide::both(guide::table(stable, "### Events"),
                          guide::every_table(unsettled, "### Events")),
              guide::set_of(starspeed::games::script::event_names()));

    // Which of them are experimental is told apart.
    std::set<std::string> experimental;
    for (const auto name : starspeed::games::script::event_names())
        if (!starspeed::games::hooks::settled_event(name))
            experimental.emplace(name);
    EXPECT_EQ(guide::every_table(unsettled, "### Events"), experimental);
    EXPECT_TRUE(experimental.contains("talk_said") && experimental.contains("screen_opened") &&
                experimental.contains("arrived"));
    EXPECT_FALSE(experimental.contains("leg_flown"));
    const std::set<std::string> functions{"answers",
                                          "menu_line",
                                          "page",
                                          "species_traits",
                                          "data",
                                          "emit",
                                          "screen.open",
                                          "talk.open",
                                          "flow.raise",
                                          "sound",
                                          "music",
                                          "scene3d",
                                          "play_scene3d",
                                          "room",
                                          "room_add",
                                          "room_open",
                                          "system_name",
                                          "system_visited",
                                          "ship_system",
                                          "has_model",
                                          "has_sound",
                                          "vars.set_any",
                                          "vars.add_any",
                                          "dock_ship",
                                          "offer_call",
                                          "offered_call",
                                          "cancel_call",
                                          "notice",
                                          "control_schemes",
                                          "docked_port",
                                          "system",
                                          "fleet_ships",
                                          "autosave",
                                          "chart_mark",
                                          "main_menu",
                                          "page_open",
                                          "ship_move",
                                          "timer.start",
                                          "timer.stop",
                                          "timer.left",
                                          "flight.animate",
                                          "flight.turn_part",
                                          "flight.slide_part",
                                          "flight.move"};
    EXPECT_EQ(guide::table(unsettled, "## Functions"), functions);
    // Every rule a game's `game.json` turns on or off is named.
    std::set<std::string> written;
    guide::names_in(guide::part(stable, "**`game.json`**", "**`prices.json`**"), written);
    const auto shipped = nlohmann::json::parse(
        starspeed::games::common::shipped_game_data_file("starspeed.hyperspeed", "game.json"));
    for (const auto& [rule, value] : shipped.at("rules").items())
        EXPECT_TRUE(written.contains(rule)) << rule;

    std::set<std::string> fight;
    for (const auto& name : guide::table(stable, "### How ships fight"))
        if (name.starts_with("fight."))
            fight.insert(name.substr(6));
    EXPECT_EQ(fight, guide::set_of(starspeed::games::script::fight_names()));

    std::set<std::string> fields;
    guide::names_in(guide::part(stable, "An object has the fields", "A ship turns by"), fields);
    EXPECT_EQ(fields, guide::set_of(starspeed::games::script::object_field_names()));
}

TEST_F(lua_mods, are_given_the_functions_the_modding_guide_lists_and_no_others) {
    ASSERT_TRUE(load_one(R"(
        for name in pairs(starspeed.game) do assert(({module = 1, api = 1, clusters = 1, species_list = 1, items = 1, playing = 1})[name], name) end
        for name, value in pairs(starspeed) do
            if name == "vars" or name == "ship" or name == "hold" or name == "screen" or name == "talk" or name == "flow" or name == "timer" or name == "flight" then
                for inner in pairs(value) do print(name .. "." .. inner) end
            else
                print(name)
            end
        end)"));
    std::set<std::string> given;
    for (const auto& line : log_)
        given.insert(line.substr(line.find(": ") + 2));
    const auto listed =
        guide::both(guide::table(guide::text("README.md"), "### What `starspeed` holds"),
                    guide::table(guide::text("experimental/README.md"), "## Functions"));
    EXPECT_EQ(given, listed);
}

TEST(mod_data, names_the_experimental_parts_of_a_data_file) {
    using starspeed::games::common::experimental_parts;
    EXPECT_EQ(experimental_parts("species.json", "{}"), std::vector<std::string>{"species.json"});
    EXPECT_EQ(experimental_parts("clusters.json", "{}"), std::vector<std::string>{"clusters.json"});
    EXPECT_EQ(experimental_parts("game.json", R"({"rules": {}, "cues": {}})"),
              std::vector<std::string>{"\"cues\" in game.json"});
    for (const char* file : {"encounters.json", "prices.json", "game.json"})
        EXPECT_TRUE(experimental_parts(file, R"({"rules": {}})").empty()) << file;
}

TEST_F(lua_species, report_the_places_the_fights_table_has_and_stop_at_its_end) {
    ASSERT_TRUE(load_one(R"(starspeed.species(2, {
        think = function(base, i) fight.object(0).cooldown = fight.size fight.object(fight.size - 1).timer = 7 end,
    }))"));
    const auto made = species(2);
    ASSERT_TRUE(made);
    made->dos()->think(world_, 1, {});
    EXPECT_EQ(world_.objects[0].cooldown, 30);
    EXPECT_EQ(world_.objects[29].timer, 7);
    EXPECT_FALSE(switched_off());
    // A table of twelve: the same mod finds it and may not reach beyond.
    combat::environment env;
    env.shape.objects = 12;
    world_ = combat::world{env};
    made->dos()->think(world_, 1, {});
    EXPECT_EQ(world_.capacity(), 12);
    EXPECT_EQ(world_.objects[0].cooldown, 12);
    EXPECT_EQ(world_.objects[11].timer, 7);
    EXPECT_FALSE(switched_off());
}

TEST_F(lua_species, refuse_an_object_past_the_end_of_a_smaller_table) {
    ASSERT_TRUE(load_one(R"(starspeed.species(2, {
        think = function(base, i) fight.object(12).timer = 7 end,
    }))"));
    combat::environment env;
    env.shape.objects = 12;
    world_ = combat::world{env};
    species(2)->dos()->think(world_, 1, {});
    EXPECT_TRUE(switched_off());
}

TEST_F(lua_mods, a_scene_says_words_waits_for_a_key_and_is_given_the_answer_of_its_choice) {
    ASSERT_TRUE(load_experimental(R"(
        local ss = starspeed
        ss.scene3d("talk", { set = false }, function(s)
            print("key", s.say({ speaker = "GUARD", text = "Halt.", key = true }), s.tick())
            local answer = s.choice({ name = "hail", speaker = "GUARD", words = "Which?",
                                      default = 2, timeout = 0,
                                      answers = { "one", { text = "two" },
                                                  { text = "three", shown = false }, "four" } })
            print("answer", answer, s.tick())
            print("menu", s.choice({ box = "menu", default = 1, answers = { "a", "b" } }))
            print("timed", s.wait_key({ ticks = 3 }), s.tick())
            s.say({ text = "bye", ticks = 5 })
            s.say({ box = { x = 5, y = 6, panel = -1 }, text = "over" })
            s.unsay()
        end))"));
    scene_run run(*loader_, "talk");
    ASSERT_TRUE(run.script);
    auto& d = *run.scene;
    EXPECT_FALSE(run.run(20));
    ASSERT_EQ(d.sayings(d.tick()).size(), 1u);
    EXPECT_EQ(d.sayings(d.tick())[0]->text, "Halt.");
    EXPECT_EQ(d.sayings(d.tick())[0]->speaker, "GUARD");
    EXPECT_EQ(d.waiting().what, starspeed::games::scene3d::wait::kind::key);
    d.press_key();
    EXPECT_FALSE(run.run(20));
    ASSERT_TRUE(d.choice());
    EXPECT_EQ(d.choice()->name, "hail");
    EXPECT_EQ(d.choice()->answers, (std::vector<std::string>{"one", "two", "four"}));
    EXPECT_EQ(d.choice()->numbers, (std::vector<int>{1, 2, 4}));
    EXPECT_EQ(d.choice()->fallback, 2);
    ASSERT_EQ(d.sayings(d.tick()).size(), 1u);
    EXPECT_EQ(d.sayings(d.tick())[0]->text, "Which?") << "its question in the words box";
    d.answer(4);
    EXPECT_FALSE(run.run(20));
    ASSERT_TRUE(d.choice());
    EXPECT_EQ(d.choice()->look.kind, starspeed::games::ui::box_kind::menu);
    EXPECT_EQ(d.choice()->name, "2");
    d.answer(1);
    ASSERT_TRUE(run.run(20));
    EXPECT_EQ(run.last, starspeed::games::scene3d::scene_script::state::finished) << log_.back();
    ASSERT_GE(log_.size(), 4u);
    EXPECT_EQ(log_[0], "m: key\ttrue\t20");
    EXPECT_EQ(log_[1], "m: answer\t4\t40");
    EXPECT_EQ(log_[2], "m: menu\t1");
    EXPECT_EQ(log_[3], "m: timed\tfalse\t63");
    // (The table of a box of its own lies over the scene's box of its kind; unsay takes it away.)
    EXPECT_TRUE(d.sayings(d.tick()).empty());
    const auto lines = d.take_log();
    const auto said = [&](const std::string& words) {
        return std::ranges::any_of(
            lines, [&](const std::string& line) { return line.find(words) != std::string::npos; });
    };
    EXPECT_TRUE(said("tick 0: say words (GUARD): Halt."));
    EXPECT_TRUE(said("tick 20: key"));
    EXPECT_TRUE(said("choice hail: 3 answers shown of 4 (answers)"));
    EXPECT_TRUE(said("tick 40: answered hail: 4"));
    EXPECT_TRUE(said("tick 63: no key"));
}

TEST_F(lua_mods,
       a_scene_refuses_words_and_choices_that_cannot_be_and_waits_for_no_key_any_key_skips) {
    ASSERT_TRUE(load_experimental(R"(
        local ss = starspeed
        local function try(what, ...) print(what, pcall(...)) end
        ss.scene3d("asks", { set = false, on_skip = function(s)
            try("skip choice", s.choice, { default = 1, answers = { "a" } })
        end }, function(s)
            try("no default", s.choice, { answers = { "a" } })
            try("not shown", s.choice, { default = 1, answers = { { text = "a", shown = false }, "b" } })
            try("no answers", s.choice, { default = 1, answers = {} })
            try("no box", s.say, { text = "x", box = "nowhere" })
            try("wrong kind", s.say, { text = "x", box = "menu" })
            try("bad key", s.say, { text = "x", box = { rows = 2 } })
            try("no font", s.say, { text = "x", box = { font = "big" } })
            try("no text", s.say, { speaker = "A" })
            try("long", s.say, { text = string.rep("a", 65537) })
            s.wait(1)
        end)
        ss.scene3d("any", { set = false, skip = "any" }, function(s)
            try("wait_key", s.wait_key)
            try("say key", s.say, { text = "x", key = true })
            s.say({ text = "x" })
        end))"));
    scene_run run(*loader_, "asks");
    ASSERT_TRUE(run.script);
    EXPECT_FALSE(run.run(1));
    run.script->skipped(*run.scene);
    scene_run any(*loader_, "any");
    ASSERT_TRUE(any.run(5));
    EXPECT_EQ(any.last, starspeed::games::scene3d::scene_script::state::finished);
    const auto refused = [&](const std::string& what, const std::string& words) {
        for (const auto& line : log_)
            if (line.starts_with("m: " + what + "\tfalse\t"))
                return line.find(words) != std::string::npos;
        return false;
    };
    EXPECT_TRUE(refused("no default", "'default' is needed"));
    EXPECT_TRUE(refused("not shown", "the default answer (1) must be shown"));
    EXPECT_TRUE(refused("no answers", "one or more answers"));
    EXPECT_TRUE(refused("no box", "the scene has no box \"nowhere\""));
    EXPECT_TRUE(refused("wrong kind", "the scene has no box \"menu\""));
    EXPECT_TRUE(refused("bad key", "rows"));
    EXPECT_TRUE(refused("no font", "the game has no font \"big\""));
    EXPECT_TRUE(refused("no text", "'text' is needed"));
    EXPECT_TRUE(refused("long", "technical ceiling"));
    EXPECT_TRUE(refused("skip choice", "cannot wait for an answer"));
    EXPECT_TRUE(refused("wait_key", "any key skips this scene"));
    EXPECT_TRUE(refused("say key", "any key skips this scene"));
    EXPECT_TRUE(loader_->mod("m")->active());
}

// ---- rooms --------------------------------------------------------------------------------------

namespace {

namespace room = starspeed::games::room;

/// A sprite of three frames of 4 by 4 (all of each drawn), its origin at the foot's middle: `idle`
/// (frame 0, for ever), `flash` (frame 1 for 2 ticks, twice, firing "ding" as it comes up) and
/// `rest` (frame 2 for 3 ticks, once).
std::shared_ptr<const starspeed::games::animation::sprite_sheet> lamp_sheet() {
    auto read = starspeed::games::supply::read_sprite(
        R"({"format": 1, "sheet": "s.png", "frames": [
            {"cut": [0, 0, 4, 4], "origin": [2, 3], "ticks": 1},
            {"cut": [4, 0, 4, 4], "origin": [2, 3], "ticks": 2},
            {"cut": [8, 0, 4, 4], "origin": [2, 3], "ticks": 3}],
          "tags": {"idle": {"from": 0, "to": 0}, "flash": {"from": 1, "to": 1, "repeat": 2},
                   "rest": {"from": 2, "to": 2, "repeat": 1}},
          "events": {"flash": {"1": "ding"}}})",
        "sprites/lamp.json",
        [](const std::string&) -> core::result<starspeed::content::image> {
            starspeed::content::image i;
            i.width = 12, i.height = 4;
            i.pixels.assign(48, 7);
            i.pal.emplace();
            return i;
        },
        {});
    EXPECT_TRUE(read) << (read ? "" : read.error().message);
    return std::make_shared<const starspeed::games::animation::sprite_sheet>(std::move(*read));
}

/// A room a script registered, played on a director of its own (no screen) as its screen plays it:
/// its function begun on the first tick, then each tick the threads whose waits are over, a click
/// on an object where asked, the sprites a tick on and their frames' names told.
struct room_run {
    std::unique_ptr<room::director> room;
    std::shared_ptr<room::room_script> script;
    room::room_script::state last = room::room_script::state::running;
    bool begun = false;

    room_run(lua_mod_loader& loader, const std::string& name, const std::string& args = {}) {
        room::room_setup setup;
        setup.space = {64, 48};
        setup.seed = 3;
        setup.sprite = [sheet = lamp_sheet()](const std::string& sprite)
            -> core::result<std::shared_ptr<const starspeed::games::animation::sprite_sheet>> {
            if (sprite == "lamp")
                return sheet;
            return core::fail(core::errc::not_found, "no sprite " + sprite);
        };
        room = std::make_unique<room::director>(std::move(setup));
        std::string why;
        script = loader.rooms()->play(name, args, why);
        EXPECT_TRUE(script) << why;
    }
    /// One tick, clicking on the object `click` (an id; empty: none) after the threads have run:
    /// whether the room goes on (not failed, not left).
    bool tick(const std::string& click = {}) {
        using state = room::room_script::state;
        if (!begun) {
            begun = true;
            last = script->begin(*room);
        } else {
            last = script->run(*room);
        }
        if (last == state::running && !click.empty()) {
            bool taken = false;
            last = script->click(*room, room->find(click), taken);
        }
        for (int part = 0; part < 2 && last == state::running && !room->leaving(); ++part) {
            if (part == 1)
                room->step();
            if (const auto events = room->take_events(); !events.empty())
                last = script->frame_events(*room, events);
        }
        static_cast<void>(room->take_sounds()); // (played at the end of the tick)
        return last == state::running && !room->leaving();
    }
    /// `n` ticks with no clicks: whether the room went on through them.
    bool ticks(int n) {
        for (int i = 0; i < n; ++i)
            if (!tick())
                return false;
        return true;
    }
};

} // namespace

TEST_F(lua_mods, a_room_runs_its_function_and_its_handlers_as_threads_resumed_at_their_waits) {
    ASSERT_TRUE(load_experimental(R"(
        local ss = starspeed
        ss.room("hall", { set = false, seed = 4 }, function(r, args)
            local door = r.object({ id = "door", name = "The door", area = { box = { 0, 0, 8, 8 } } })
            print("entered", r.tick(), args.who, r.space())
            r.wait(5)
            print("ready", r.tick(), pcall(ss.random, 3))
            r.thread(function(r) while true do r.wait(10) print("tock", r.tick()) end end)
            function door:on_click()
                print("knock", r.tick(), self.id)
                r.wait(3)
                print("opened", r.tick())
            end
        end))"));
    room_run run(*loader_, "hall", R"({"who": "Pell"})");
    ASSERT_TRUE(run.script);
    ASSERT_TRUE(run.tick());
    EXPECT_TRUE(run.script->blocking()) << "the room's function blocks until it returns";
    ASSERT_TRUE(run.ticks(7)); // (to tick 8)
    EXPECT_FALSE(run.script->blocking());
    ASSERT_TRUE(run.tick("door"));
    EXPECT_TRUE(run.script->blocking());
    // (A click while a handler blocks is not taken.)
    bool taken = true;
    EXPECT_EQ(run.script->click(*run.room, 0, taken), room::room_script::state::running);
    EXPECT_FALSE(taken);
    ASSERT_TRUE(run.ticks(20));
    EXPECT_FALSE(run.script->blocking());
    ASSERT_GE(log_.size(), 6u);
    EXPECT_EQ(log_[0], "m: entered\t0\tPell\t64\t48");
    EXPECT_TRUE(log_[1].starts_with("m: ready\t5\tfalse\t")) << log_[1];
    EXPECT_NE(log_[1].find("r.random gives the room's own"), std::string::npos) << log_[1];
    EXPECT_EQ(log_[2], "m: knock\t8\tdoor");
    EXPECT_EQ(log_[3], "m: opened\t11");
    EXPECT_EQ(log_[4], "m: tock\t15");
    EXPECT_EQ(log_[5], "m: tock\t25");
    EXPECT_EQ(stream_.state(), 5u) << "no number of the game's is drawn";
    // Left, every thread is dropped.
    run.script->left(*run.room);
    EXPECT_FALSE(run.script->blocking());
    EXPECT_EQ(loader_->mod("m")->live_threads(), 0u);
}

TEST_F(lua_mods, a_rooms_objects_play_their_states_wait_for_their_tags_and_hear_their_frames) {
    ASSERT_TRUE(load_experimental(R"(
        local ss = starspeed
        ss.room("lamps", { set = false, on_leave = function(r, args) print("left", r.tick()) end },
          function(r)
            local lamp = r.object({ id = "lamp", name = "A lamp", sprite = "lamp", at = { 10, 10 },
                                    states = { idle = { tag = "idle" }, lit = { tag = "flash", next = "dim" },
                                               dim = { tag = "rest", next = "idle" } } })
            print("same handle", r.object("lamp") == lamp, lamp:state(), lamp:name())
            function lamp:on_frame(name) print("frame", name, r.tick(), pcall(r.wait, 1)) end
            function lamp:on_click()
                self:set_state("lit")
                self:wait_tag()
                print("lit done", r.tick(), self:state())
                self:wait_tag()
                print("dim done", r.tick(), self:state())
                print(pcall(self.set_state, self, "gone"))
                print(pcall(r.object, { id = "lamp", sprite = "lamp" }))
                print(pcall(r.object, "nothing"))
                print(pcall(r.object, { id = "x", sprite = "none" }))
                self:set_name(nil)
                r.leave()
                print("never")
            end
        end))"));
    room_run run(*loader_, "lamps");
    ASSERT_TRUE(run.tick());
    ASSERT_TRUE(run.tick("lamp"));
    for (int t = 0; t < 30 && run.tick(); ++t)
        ;
    EXPECT_TRUE(run.room->leaving());
    run.script->left(*run.room);
    ASSERT_GE(log_.size(), 8u) << (log_.empty() ? "" : log_.back());
    EXPECT_EQ(log_[0], "m: same handle\ttrue\tidle\tA lamp");
    // (The flash's frame fires as the state begins and as it comes round; an on_frame cannot wait.)
    EXPECT_TRUE(log_[1].starts_with("m: frame\tding\t1\tfalse")) << log_[1];
    EXPECT_NE(log_[1].find("cannot wait"), std::string::npos) << log_[1];
    EXPECT_TRUE(log_[2].starts_with("m: frame\tding\t3\tfalse")) << log_[2];
    // (Two passes of 2 ticks from tick 1: it ends on tick 5, and the handler goes on at 5.)
    EXPECT_EQ(log_[3], "m: lit done\t5\tdim");
    EXPECT_EQ(log_[4], "m: dim done\t8\tidle");
    EXPECT_NE(log_[5].find("o:set_state: the object 'lamp' has no state 'gone'"), std::string::npos)
        << log_[5];
    EXPECT_NE(log_[6].find("there is an object with the id 'lamp' already"), std::string::npos)
        << log_[6];
    EXPECT_NE(log_[7].find("the room has no object \"nothing\""), std::string::npos) << log_[7];
    EXPECT_NE(log_[8].find("the sprite 'none': no sprite none"), std::string::npos) << log_[8];
    EXPECT_EQ(log_.back(), "m: left\t8");
    EXPECT_FALSE(run.room->pointable(0));
}

TEST_F(lua_mods, a_rooms_script_hears_the_keys_it_registered_while_no_handler_blocks) {
    using state = room::room_script::state;
    ASSERT_TRUE(load_experimental(R"(
        local ss = starspeed
        ss.register_action("mod.m.bag", { "key:i" }, "room")
        ss.register_action("mod.m.map", { "key:m" }, "room")
        ss.register_action("mod.m.log", { "key:l" }, "chart")
        ss.room("hall", { set = false }, function(r)
            r.on_key("bag", function(r)
                print("bag", r.tick())
                r.wait(3)
                print("shut", r.tick())
                r.on_key("mod.m.bag", function() print("another") end)
            end)
            r.on_key("map", print)
            r.on_key("map", nil)
            print(pcall(r.on_key, "log", print))
            print(pcall(r.on_key, "bag", 3))
            r.wait(2)
        end))"));
    room_run run(*loader_, "hall");
    ASSERT_TRUE(run.tick());
    EXPECT_EQ(run.script->keys(), std::vector<std::string>{"mod.m.bag"});
    ASSERT_EQ(log_.size(), 2u);
    EXPECT_TRUE(log_[0].starts_with("m: false")) << "a key of the chart's is not heard in a room";
    EXPECT_TRUE(log_[1].starts_with("m: false")) << log_[1];
    log_.clear();
    // (The room's function still blocks: the key is lost.)
    EXPECT_EQ(run.script->key(*run.room, "mod.m.bag"), state::running);
    ASSERT_TRUE(run.ticks(3));
    ASSERT_FALSE(run.script->blocking());
    EXPECT_TRUE(log_.empty());
    EXPECT_EQ(run.script->key(*run.room, "mod.m.bag"), state::running);
    EXPECT_TRUE(run.script->blocking()) << "it runs as an on_click does";
    ASSERT_TRUE(run.ticks(5));
    EXPECT_FALSE(run.script->blocking());
    EXPECT_EQ(run.script->key(*run.room, "mod.m.bag"), state::running);
    EXPECT_EQ(log_, (std::vector<std::string>{"m: bag\t4", "m: shut\t7", "m: another"}));
}

TEST_F(lua_mods, a_rooms_script_asks_which_keys_are_down) {
    ASSERT_TRUE(load_experimental(R"(
        local ss = starspeed
        ss.register_action("mod.m.flip", { "key:z", "pad:west" }, "room")
        ss.register_action("mod.m.log", { "key:l" }, "chart")
        ss.room("table", { set = false }, function(r)
            print(pcall(r.down, "log"))
            print(pcall(r.arrows, "mine"))
            print(pcall(r.point, "nothing"))
            r.thread(function()
                while true do
                    print(r.down("flip"), r.down("mod.m.flip"), r.down("ui.left"))
                    r.wait(1)
                end
            end)
        end))"));
    room_run run(*loader_, "table");
    starspeed::input::bindings bound;
    bound.set("mod.m.flip", {"key:q", "pad:west"}); // (the player's own key in place of Z)
    bound.set("ui.left", {"key:left", "pad:dpad_left"});
    starspeed::input::input_state keys(bound);
    const auto told = [&](std::initializer_list<std::pair<const char*, bool>> events) {
        for (const auto& [code, down] : events)
            keys.handle({starspeed::input::input_event::kind::button, code, down});
        run.room->hear(&keys);
        EXPECT_TRUE(run.tick());
        run.room->hear(nullptr);
        keys.end_tick();
        return log_.back();
    };
    EXPECT_EQ(told({}), "m: false\tfalse\tfalse");
    ASSERT_EQ(log_.size(), 4u);
    EXPECT_NE(log_[0].find("there is no action 'log'"), std::string::npos) << log_[0];
    EXPECT_NE(log_[1].find("r.arrows(\"script\")"), std::string::npos) << log_[1];
    EXPECT_NE(log_[2].find("no object \"nothing\""), std::string::npos) << log_[2];
    EXPECT_EQ(told({{"key:z", true}}), "m: false\tfalse\tfalse") << "the player gave it another";
    EXPECT_EQ(told({{"key:q", true}}), "m: true\ttrue\tfalse");
    EXPECT_EQ(told({{"key:left", true}}), "m: true\ttrue\ttrue") << "two at once";
    EXPECT_EQ(told({}), "m: true\ttrue\ttrue") << "for as long as they are held";
    EXPECT_EQ(told({{"key:q", false}}), "m: false\tfalse\ttrue");
    EXPECT_EQ(told({{"pad:west", true}, {"pad:west", false}}), "m: true\ttrue\ttrue")
        << "pressed and let go within the tick";
    EXPECT_EQ(told({{"key:q", true}, {"key:left_alt", true}}), "m: false\tfalse\ttrue")
        << "with Alt a key is the program's";
    // (Nobody's keys are told where no player is.)
    ASSERT_TRUE(run.tick());
    EXPECT_EQ(log_.back(), "m: false\tfalse\tfalse");
}

TEST_F(lua_mods, a_room_that_is_watched_is_skipped_by_its_own_function) {
    ASSERT_TRUE(load_experimental(R"(
        local ss = starspeed
        ss.room("watched", { set = false, skip = function(r, args)
              print("skip", r.tick(), pcall(r.wait, 1))
              if r.tick() > 3 then r.leave() end
            end },
          function(r) r.thread(function() while true do r.wait(1) end end) end))"));
    room_run run(*loader_, "watched");
    ASSERT_TRUE(run.tick());
    ASSERT_TRUE(run.script->options().skips);
    EXPECT_EQ(run.script->skip(*run.room), room::room_script::state::running);
    EXPECT_FALSE(run.room->leaving());
    ASSERT_TRUE(run.ticks(5));
    EXPECT_EQ(run.script->skip(*run.room), room::room_script::state::running);
    EXPECT_TRUE(run.room->leaving());
    ASSERT_EQ(log_.size(), 2u);
    EXPECT_NE(log_[0].find("cannot wait"), std::string::npos) << log_[0];
}

TEST_F(lua_mods, an_error_in_a_room_ends_it_and_leaves_the_mod_on) {
    ASSERT_TRUE(load_experimental(R"(
        local ss = starspeed
        ss.on("game_loaded", function() print("still heard") end)
        ss.room("broken", { set = false }, function(r)
            r.wait(2)
            r.object({ id = "door", area = { box = { 0, 0, 1, 1 } } })
        end)
        ss.room("clumsy", { set = false }, function(r)
            local door = r.object({ id = "door", name = "Door", area = { box = { 0, 0, 1, 1 } } })
            function door:on_click() r.wait(1) nothing_here() end
        end))"));
    room_run broken(*loader_, "broken");
    ASSERT_TRUE(broken.ticks(2));
    EXPECT_FALSE(broken.tick());
    EXPECT_EQ(broken.last, room::room_script::state::failed);
    EXPECT_NE(broken.script->error().find("a hotspot, which is only found by its 'name'"),
              std::string::npos)
        << broken.script->error();
    room_run clumsy(*loader_, "clumsy");
    ASSERT_TRUE(clumsy.tick());
    ASSERT_TRUE(clumsy.tick("door"));
    EXPECT_FALSE(clumsy.tick());
    EXPECT_NE(clumsy.script->error().find("main.lua:"), std::string::npos)
        << clumsy.script->error();
    EXPECT_TRUE(loader_->mod("m")->active());
    publish(hooks::game_loaded{});
    EXPECT_EQ(log_.back(), "m: still heard");
}

TEST_F(lua_mods, register_rooms_in_their_main_chunk_and_ask_for_one_as_a_request) {
    const std::vector<std::pair<std::string, std::string>> refused{
        {"starspeed.room('Hall', function() end)", "is no name of a room"},
        {"starspeed.room('a', { leave = 'never' }, function() end)", "'leave' must be"},
        {"starspeed.room('a', { music_after = 'loud' }, function() end)", "'music_after' must be"},
        {"starspeed.room('a', { walls = 1 }, function() end)", "nothing called 'walls'"},
        {"starspeed.room('a', { on_leave = 3 }, function() end)", "'on_leave' must be a function"},
        {"starspeed.room('a', { skip = 'escape' }, function() end)", "'skip' must be a function"},
        {"starspeed.room('a', { set = 'Bad' }, function() end)", "'set' must be the name"},
        {"starspeed.room('a', function() end) starspeed.room('a', function() end)",
         "registered already (by mod m)"},
        {"starspeed.room('a', function() end) starspeed.room_open('a')",
         "not for the mod's main chunk"},
    };
    for (const auto& [source, words] : refused) {
        const auto loaded = load_experimental(source);
        ASSERT_FALSE(loaded) << source;
        EXPECT_NE(loaded.error().message.find(words), std::string::npos) << source << "\n"
                                                                         << loaded.error().message;
    }
    ASSERT_TRUE(load_experimental(R"(
        local ss = starspeed
        local kept
        ss.room("hall", { leave = "script", music = "silence", music_after = "stop" },
                function(r) kept = r end)
        ss.on("game_loaded", function()
            print(pcall(ss.room, "b", function() end))
            ss.room_open("hall", { n = 2 })
            print(pcall(ss.room_open, "nothing"))
            print(pcall(ss.room_open, "hall", nil, { here = 1 }))
            print(pcall(kept.wait, 3))
        end))"));
    const auto options = loader_->rooms()->options("hall");
    ASSERT_TRUE(options);
    EXPECT_FALSE(options->leave_by_key);
    EXPECT_EQ(options->music, "silence");
    EXPECT_TRUE(options->music_stops_after);
    EXPECT_EQ(options->set, "hall");
    EXPECT_EQ(loader_->rooms()->names(), (std::vector<std::string>{"hall"}));
    EXPECT_EQ(loader_->rooms()->mod_of("hall"), "m");
    room_run run(*loader_, "hall");
    ASSERT_TRUE(run.ticks(2));
    log_.clear();
    publish(hooks::game_loaded{});
    ASSERT_EQ(log_.size(), 4u);
    EXPECT_NE(log_[0].find("for the mod's main chunk"), std::string::npos) << log_[0];
    EXPECT_NE(log_[1].find("there is no room 'nothing'"), std::string::npos) << log_[1];
    EXPECT_NE(log_[2].find("'here' must be true or false"), std::string::npos) << log_[2];
    EXPECT_NE(log_[3].find("is for a room that is being played"), std::string::npos) << log_[3];
    const auto& asked = loader_->requests()->openings();
    ASSERT_EQ(asked.size(), 1u);
    EXPECT_EQ(asked[0].what, hooks::script_request::kind::room);
    EXPECT_EQ(asked[0].name, "hall");
    EXPECT_EQ(nlohmann::json::parse(asked[0].texts.at("arguments")),
              nlohmann::json::parse(R"({"n": 2})"));
    std::string why;
    EXPECT_EQ(loader_->rooms()->play("nothing", "", why), nullptr);
    EXPECT_EQ(why, "no script registered a room called 'nothing'");
}

TEST_F(lua_mods, a_rooms_threads_share_one_tick_of_the_games_instructions_where_it_limits_them) {
    script_instructions_ = 10'000'000;
    // Each thread runs some four to eight million instructions a tick: alone that is within the ten
    // million this game lets a call run, three together pass it in their first tick, and the room
    // ends.
    ASSERT_TRUE(load_experimental(R"(
        local ss = starspeed
        local function busy(r) while true do local n = 0 for i = 1, 2200000 do n = n + i end r.wait(1) end end
        ss.room("one", { set = false }, function(r) r.thread(busy) end)
        ss.room("two", { set = false }, function(r) r.thread(busy) r.thread(busy) r.thread(busy) end))"));
    room_run one(*loader_, "one");
    EXPECT_TRUE(one.ticks(5)) << one.script->error();
    room_run two(*loader_, "two");
    EXPECT_FALSE(two.tick());
    EXPECT_EQ(two.last, room::room_script::state::failed);
    EXPECT_NE(two.script->error().find("ran too long"), std::string::npos) << two.script->error();
    EXPECT_TRUE(loader_->mod("m")->active());
    // (A call made from outside afterwards counts from nothing again.)
    room_run again(*loader_, "one");
    EXPECT_TRUE(again.ticks(2)) << again.script->error();
}

TEST_F(lua_mods, a_rooms_threads_run_as_long_as_they_run_where_the_game_sets_no_limit) {
    ASSERT_TRUE(load_experimental(R"(
        local ss = starspeed
        local function busy(r) while true do local n = 0 for i = 1, 2200000 do n = n + i end r.wait(1) end end
        ss.room("two", { set = false }, function(r) r.thread(busy) r.thread(busy) r.thread(busy) end))"));
    room_run two(*loader_, "two");
    EXPECT_TRUE(two.ticks(3)) << two.script->error();
}

TEST_F(lua_mods, a_room_refuses_sounds_past_a_ticks_ceiling_and_counts_letters_not_bytes) {
    ASSERT_TRUE(load_experimental(R"(
        local ss = starspeed
        ss.room("noisy", { set = false }, function(r)
            local ok, why = pcall(function() for i = 1, 5000 do r.sound("x") end end)
            print("sounds", ok, why)
            print("stop", pcall(r.stop_sound, 1 << 40))
            r.wait(1)
            print("next tick", pcall(r.sound, "x"), pcall(r.clear, 1 << 40))
            local door = r.object({ id = "door", name = "D", area = { box = { 0, 0, 1, 1 } } })
            print("name", pcall(door.set_name, door, string.rep("\u{e9}", 4000)))
            print("name", pcall(door.set_name, door, string.rep("\u{e9}", 4001)))
            print("caption", pcall(r.caption, { text = string.rep("\u{e9}", 4000) }))
        end))"));
    room_run run(*loader_, "noisy");
    ASSERT_TRUE(run.ticks(3)) << run.script->error();
    std::vector<std::string> said;
    for (const auto& line : log_)
        if (line.find("no sound called") == std::string::npos)
            said.push_back(line);
    ASSERT_EQ(said.size(), 6u);
    EXPECT_NE(said[0].find("m: sounds\tfalse\t"), std::string::npos) << said[0];
    EXPECT_NE(said[0].find("more than 4096 sounds started or stopped"), std::string::npos)
        << said[0];
    EXPECT_TRUE(said[1].starts_with("m: stop\tfalse\t"))
        << said[1] << " (the orders of this tick are spent)";
    EXPECT_EQ(said[2], "m: next tick\ttrue\ttrue");
    EXPECT_EQ(said[3], "m: name\ttrue");
    EXPECT_TRUE(said[4].starts_with("m: name\tfalse\t")) << said[4];
    EXPECT_TRUE(said[5].starts_with("m: caption\ttrue\t")) << said[5];
}

TEST_F(lua_mods, a_room_says_words_waits_for_them_and_is_given_the_answer_of_its_choice) {
    ASSERT_TRUE(load_experimental(R"(
        local ss = starspeed
        ss.room("parlour", { set = false, talks = { pell = { by = "lamp", species = 2 } } },
          function(r)
            local lamp = r.object({ id = "lamp", name = "A lamp", sprite = "lamp", at = { 10, 10 } })
            print("aside", r.say_background({ at = { 30, 5 }, text = "hum", ticks = 50 }), r.tick())
            print("said", r.say({ by = lamp, text = "Hello there", tag = "flash" }), r.tick())
            print("said at", r.say({ at = { 5, 5 }, text = "x", ticks = 3 }), r.tick())
            print("chose", r.choice({ answers = { "one", { text = "two", shown = false }, "three" },
                                      default = 3, timeout = 4, words = "Which?", by = "lamp" }), r.tick())
            print(pcall(r.say, { text = "no one" }))
            print(pcall(r.say, { by = "nobody", text = "x" }))
            print(pcall(r.say, { by = lamp, text = "x", tag = "dance" }))
            print(pcall(r.choice, { answers = { "a" } }))
            print(pcall(r.choice, { answers = { { text = "a", shown = false }, "b" }, default = 1 }))
            print(pcall(r.talk, "nobody"))
            print(pcall(r.say, { by = lamp, text = "x", box = { kind = "answers" } }))
            r.thread(function(r)
                print(pcall(r.choice, { answers = { "a" }, default = 1 }))
                print(pcall(r.talk, "pell"))
            end)
            r.wait(1)
            r.talk("pell")
            print("talked", r.tick())
        end))"));
    room_run run(*loader_, "parlour");
    ASSERT_TRUE(run.tick());
    auto& d = *run.room;
    // The words in the background and those the function waits on, which its lamp talks for (its
    // tag for the talk).
    ASSERT_EQ(d.lines().size(), 2u);
    EXPECT_FALSE(d.lines()[0].skippable);
    EXPECT_TRUE(d.lines()[1].skippable) << "the room's function blocks";
    EXPECT_EQ(d.lines()[1].until, 70 + 4 * 10);
    EXPECT_EQ(d.at(0).figure->tag(), "flash");
    ASSERT_TRUE(run.ticks(2));
    EXPECT_TRUE(d.skip_lines());
    EXPECT_EQ(d.at(0).figure->tag(), "idle") << "skipped, it plays its state again";
    // The choice: the answers shown, its question over the lamp; its timeout takes the default.
    for (int t = 0; t < 20 && !d.choice(); ++t)
        ASSERT_TRUE(run.tick());
    ASSERT_TRUE(d.choice());
    EXPECT_EQ(d.choice()->answers, (std::vector<std::string>{"one", "three"}));
    EXPECT_EQ(d.choice()->numbers, (std::vector<int>{1, 3}));
    ASSERT_EQ(d.lines().size(), 2u) << "the words in the background, and the question";
    EXPECT_EQ(d.lines()[1].text, "Which?");
    EXPECT_EQ(d.lines()[1].object, 0);
    ASSERT_TRUE(run.ticks(5));
    EXPECT_FALSE(d.choice());
    EXPECT_EQ(d.take_answers_told(), (std::vector<std::pair<std::string, int>>{{"1", 3}}));
    // The talk is asked of the screen; ended, the function goes on.
    ASSERT_TRUE(run.ticks(2));
    const auto asked = d.take_talk();
    ASSERT_TRUE(asked);
    EXPECT_EQ(asked->name, "pell");
    EXPECT_EQ(asked->species, 2);
    EXPECT_EQ(asked->object, 0);
    EXPECT_TRUE(run.script->blocking());
    d.talk_ended(asked->serial);
    ASSERT_TRUE(run.ticks(1));
    EXPECT_FALSE(run.script->blocking());
    ASSERT_GE(log_.size(), 14u) << (log_.empty() ? "" : log_.back());
    EXPECT_EQ(log_[0], "m: aside\t1\t0");
    EXPECT_EQ(log_[1], "m: said\ttrue\t3");
    EXPECT_EQ(log_[2], "m: said at\tfalse\t6");
    EXPECT_EQ(log_[3], "m: chose\t3\t10");
    const auto says = [&](std::size_t at, const std::string& words) {
        EXPECT_NE(log_[at].find(words), std::string::npos) << log_[at];
    };
    says(4, "r.say: 'by' (an object) or 'at' (a place) is needed");
    says(5, "r.say: 'by': the room has no object \"nobody\"");
    says(6, "r.say: 'tag': the object has no sprite with a tag \"dance\"");
    says(7, "r.choice: 'default' is needed");
    says(8, "r.choice: the default answer (1) must be shown");
    says(9, "r.talk: the room has no talk \"nobody\"");
    says(10, "box");
    says(11, "r.choice: is for the room's function or an on_click");
    says(12, "r.talk: is for the room's function or an on_click");
    EXPECT_TRUE(log_.back().starts_with("m: talked\t")) << log_.back();
}

TEST_F(lua_rules, a_room_runs_an_action_its_script_offers_conversations) {
    ASSERT_TRUE(load_experimental(R"(
        local ss = starspeed
        local held
        ss.action("mod.m.ring", function(call)
            held.caption({ text = call.name .. "/" .. call.arg .. "/" .. call.species })
            return { handled = call.arg ~= "no", follow_up = "" }
        end)
        ss.action("mod.m.wait", function() held.wait(5) end)
        ss.action("mod.m.fail", function() error("no bell") end)
        ss.action("mod.m.trade", function() return { handled = true, follow_up = "trade" } end)
        ss.action("mod.m.open", function() return { open = "engine_room" } end)
        ss.action("mod.m.none", function() end)
        ss.room("parlour", { set = false }, function(r)
            held = r
            print("rang", r.action("mod.m.ring:twice"), r.action("mod.m.ring:no"))
            for _, name in ipairs({ "wait", "fail", "trade", "open", "none", "gone" }) do
                print(pcall(r.action, "mod.m." .. name))
            end
            r.wait(2)  -- (the room's function may still wait)
            print("waited", r.tick())
        end))"));
    EXPECT_EQ(loader_->rooms()->actions("m").size(), 6u);
    EXPECT_TRUE(loader_->rooms()->actions("another").empty());
    room_run run(*loader_, "parlour");
    ASSERT_TRUE(run.ticks(4));
    ASSERT_EQ(run.room->captions().size(), 2u);
    EXPECT_EQ(run.room->captions()[0].text, "mod.m.ring/twice/0");
    ASSERT_EQ(log_.size(), 8u);
    EXPECT_EQ(log_[0], "m: rang\ttrue\tfalse");
    int at = 1;
    for (const char* words :
         {"cannot wait", "no bell", "asks for a page", "asks for a page",
          "must answer with a table", "the script has no action 'mod.m.gone'"}) {
        EXPECT_NE(log_[static_cast<std::size_t>(at)].find(words), std::string::npos)
            << log_[static_cast<std::size_t>(at)];
        ++at;
    }
    EXPECT_EQ(log_[7], "m: waited\t2");
}

TEST_F(lua_mods, a_rooms_talks_are_refused_unless_each_names_its_species_and_its_keys_are_good) {
    for (const char* talks :
         {R"({ pell = { by = "The lamp", species = 2 } })", R"({ pell = { by = "lamp" } })",
          R"({ pell = { by = "lamp", species = 300 } })",
          R"({ ["Bad name"] = { by = "lamp", species = 2 } })",
          R"({ pell = { by = "lamp", species = 2, mood = 1 } })", "3"}) {
        log_.clear();
        const auto loaded = load_experimental(std::string(R"(
            starspeed.room("parlour", { set = false, talks = )") +
                                              talks + R"( }, function(r) end))");
        EXPECT_FALSE(loaded) << talks;
    }
}

TEST_F(lua_rules, say_what_a_species_will_not_give_while_the_table_holds_something) {
    ASSERT_TRUE(load_one(R"(
        starspeed.override("trade.refuse", function(base, a)
            local out = base(a).refused
            if a.species == 3 and #a.offered > 0 then
                out[#out + 1] = {item = a.offered[1], message = "NOT " .. a.offered[1]}
            end
            return {refused = out}
        end)
    )"));
    const auto& trade = *ext::service_ref<hooks::trade_rules>(services_);
    const std::vector<trade::refusal> standard{{2, "NO"}};
    const auto answer = trade.refusals(3, {0, 0}, {}, standard);
    ASSERT_FALSE(switched_off()) << (log_.empty() ? "" : log_[0]);
    ASSERT_EQ(answer.size(), 2u);
    EXPECT_EQ(answer[0], standard[0]);
    EXPECT_EQ(answer[1].item, 0);
    EXPECT_EQ(trade.refusals(4, {0}, {}, standard), standard);
}

TEST_F(lua_mods, a_script_reads_the_ships_the_pack_gives_a_people) {
    const auto added = starspeed::games::common::add_game_data(data_, "rules/fleet_ships.json",
                                                               R"({"peoples": {"orrow": {"ships": {
              "hammer": {"hull": 3200, "radius": 1812, "top_speed": 120, "turn_rate": 2048, "model": 256,
                         "weapons": {"heavy": {"damage": 80, "reach": 4000, "cooldown": 30, "life": 60,
                                               "model": 17}}}},
              "fleets": [[{"kind": "hammer", "place": [0, 9000, -5]}]], "paced": false}}})");
    ASSERT_TRUE(added) << added.error().message;
    const auto loaded = load_experimental(R"(
        local ships, fleets, paced = starspeed.fleet_ships("orrow")
        local gun, start = ships.hammer.weapons.heavy, fleets[1][1]
        print(ships.hammer.hull, ships.hammer.accel, gun.reach, gun.speed, #fleets, start.kind, start.place[2],
              start.place[3], start.heading, paced)
        ships.hammer.hull = 1
        print(starspeed.fleet_ships("orrow").hammer.hull)
        print(select(2, pcall(starspeed.fleet_ships, "sesh")))
        print(select(2, pcall(starspeed.fleet_ships, 3))))");
    ASSERT_TRUE(loaded) << loaded.error().message;
    ASSERT_EQ(log_.size(), 4u);
    EXPECT_EQ(log_[0], "m: 3200\t0\t4000\t0\t1\thammer\t9000\t-5\t32768\tfalse");
    EXPECT_EQ(log_[1], "m: 3200") << "each call gives tables of its own";
    EXPECT_NE(log_[2].find("gives no ships to a people of that name. It has: orrow."),
              std::string::npos)
        << log_[2];
    EXPECT_NE(log_[3].find("takes the name of a people"), std::string::npos) << log_[3];
}

TEST_F(lua_mods, a_game_with_no_file_of_ships_says_so) {
    const auto loaded = load_experimental("starspeed.fleet_ships('orrow')");
    EXPECT_TRUE(!loaded || !modules_.skipped().empty());
    std::string all = loaded ? "" : loaded.error().message;
    for (const auto& line : log_)
        all += line;
    for (const auto& why : modules_.skipped())
        all += why;
    EXPECT_NE(all.find("the game has no rules/fleet_ships.json"), std::string::npos) << all;
}
