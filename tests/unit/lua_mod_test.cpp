// Loading mods written in Lua, and what they are given of the game.
#include "games/common/hooks/events.h"
#include "games/common/hooks/traits.h"
#include "games/common/hooks/travel_rules.h"
#include "games/common/script/lua_mod_loader.h"

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <lua.h>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;
namespace ext = starspeed::ext;
namespace core = starspeed::core;
namespace hooks = starspeed::games::hooks;
using starspeed::games::script::lua_mod_loader;
using starspeed::games::script::lua_sources;

/// A module's host that keeps nothing but what is registered on the events.
class listening_host final : public hooks::mod_host {
public:
    listening_host(ext::context& context, starspeed::games::ui::action_registry& actions)
        : context_(context), actions_(actions) {}
    std::string_view id() const override { return context_.current_mod(); }
    ext::context& context() override { return context_; }
    core::result<void> register_action(starspeed::games::ui::binding_entry action) override {
        return actions_.add(id(), std::move(action));
    }
    void register_flight_layer(starspeed::games::controls::flight_layer_spec) override {}
    void register_species_maker(std::string,
                                starspeed::games::combat::species_makers::maker) override {}
    std::shared_ptr<const starspeed::games::combat::species_makers>
    species_maker_catalog() const override {
        return {};
    }
    void register_aftermath(std::string, hooks::species_handlers::aftermath) override {}
    void register_spared_base(std::string, hooks::species_handlers::spared_base) override {}
    void register_story_event(std::string, hooks::species_handlers::story_event) override {}
    void register_stock_rule(std::string, hooks::species_handlers::stock_rule) override {}
    std::shared_ptr<const hooks::species_handlers> species_handler_catalog() const override {
        return {};
    }
    core::result<void> add_data(std::string_view, std::string_view) override { return {}; }

private:
    ext::context& context_;
    starspeed::games::ui::action_registry& actions_;
};

/// Mods on disk, loaded as the program loads them.
class lua_mods : public ::testing::Test {
protected:
    void SetUp() override {
        root_ = fs::temp_directory_path() /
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
        sources.variables = [this] { return playing_ ? &vars_ : nullptr; };
        sources.data = &data_;
        sources.game_module = "starspeed.some-game";
        sources.log = [this](std::string_view mod, std::string_view line) {
            log_.push_back(std::string(mod) + ": " + std::string(line));
        };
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
    template <class Event> bool publish(Event e) { return events_.publish(e); }

    fs::path root_;
    core::shared_rng stream_{5};
    ext::registry services_;
    ext::event_bus events_;
    ext::context context_{services_, events_};
    ext::module_loader modules_;
    std::shared_ptr<lua_mod_loader> loader_;
    hooks::game_data data_;
    starspeed::games::ui::action_registry actions_;
    hooks::variable_map vars_;
    bool playing_ = true;
    std::vector<std::string> log_;
};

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

TEST_F(lua_mods, have_no_variables_without_a_game) {
    playing_ = false;
    const auto loaded = load_one("starspeed.vars.get('x')");
    ASSERT_FALSE(loaded);
    EXPECT_NE(loaded.error().message.find("no game is being played"), std::string::npos)
        << loaded.error().message;
    EXPECT_TRUE(vars_.empty());
}

TEST_F(lua_mods, hear_every_event_with_what_it_tells) {
    const auto loaded = load_one(R"(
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
                              "fight_ended", "trade_completed", "deposit_mined"} do show(name) end)");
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
    publish(hooks::fight_ended{3, 1, true});
    publish(hooks::trade_completed{5, {1, 2}, {9}});
    publish(hooks::deposit_mined{{6}, 4});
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
                        "m: talk_closed\tspecies=4",
                        "m: fight_started\tlevel=1 species=3",
                        "m: fight_ended\tlevel=1 species=3 won=true",
                        "m: trade_completed\tgiven=1,2 received=9 species=5",
                        "m: deposit_mined\tsystem=6 type=4",
                    }));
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
        ss.register_action("mod.m.shout", {}, "fight")
        ss.on("game_loaded", function() ss.register_action("mod.m.late", {}, "both") end))");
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
    publish(hooks::game_loaded{});
    EXPECT_EQ(actions_.table().size(), own + 2);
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

// The example in mods/examples, as a player would copy it.
TEST_F(lua_mods, the_play_statistics_example_counts_a_game_and_keeps_the_counts) {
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
    publish(hooks::fight_ended{2, 2, true});
    publish(hooks::fight_ended{2, 3, false});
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
    // What it keeps comes back with the saved game, and a new game begins it again.
    const auto saved = loader_->collect();
    loader_->new_game();
    log_.clear();
    publish(hooks::before_save{});
    EXPECT_EQ(log_, (std::vector<std::string>{"play-stats: deposits mined: 0"}));
    loader_->restore(saved);
    log_.clear();
    publish(hooks::before_save{});
    EXPECT_EQ(log_, written);
}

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

} // namespace
