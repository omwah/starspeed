#include "ext/context.h"
#include "ext/load_order.h"
#include "ext/mod_manifest.h"
#include "temp_root.h"

#include <gtest/gtest.h>

using namespace starspeed::ext;
using starspeed::core::errc;

namespace {
mod_manifest mod(std::string id, std::string ver = "1.0.0") {
    mod_manifest m;
    m.id = std::move(id);
    m.ver = *parse_version(ver);
    return m;
}
std::vector<std::string> ids(const std::vector<mod_manifest>& v) {
    std::vector<std::string> out;
    for (auto& m : v)
        out.push_back(m.id);
    return out;
}
} // namespace

TEST(version, parses_and_orders) {
    EXPECT_EQ(*parse_version("1"), (version{1, 0, 0}));
    EXPECT_EQ(*parse_version("1.2"), (version{1, 2, 0}));
    EXPECT_LT(*parse_version("1.2.3"), *parse_version("1.10.0"));
    EXPECT_FALSE(parse_version("1.x"));
    EXPECT_FALSE(parse_version("1.2.3.4"));
    EXPECT_FALSE(parse_version(""));
    EXPECT_EQ(to_string(version{1, 2, 3}), "1.2.3");
}

TEST(manifest, parses_a_full_manifest) {
    auto m = parse_manifest(R"(
        id = "better-trade"
        name = "Better Trade"
        version = "1.2.0"
        kind = "lua"
        entry = "main.lua"
        depends = ["core-fixes >= 1.0", "plain"]
        load_after = ["other"]
        conflicts = ["old-trade"]
    )");
    ASSERT_TRUE(m) << m.error().message;
    EXPECT_EQ(m->id, "better-trade");
    EXPECT_EQ(m->name, "Better Trade");
    EXPECT_EQ(m->ver, (version{1, 2, 0}));
    EXPECT_EQ(m->kind, mod_kind::lua);
    EXPECT_EQ(m->entry, "main.lua");
    ASSERT_EQ(m->depends.size(), 2u);
    EXPECT_EQ(m->depends[0].id, "core-fixes");
    EXPECT_EQ(m->depends[0].minimum, (version{1, 0, 0}));
    EXPECT_EQ(m->depends[1].minimum, (version{}));
    EXPECT_EQ(m->load_after, std::vector<std::string>{"other"});
    EXPECT_EQ(m->conflicts, std::vector<std::string>{"old-trade"});
}

TEST(manifest, minimal_manifest_defaults_name_to_id) {
    auto m = parse_manifest("id='x'\nversion='1'\nkind='data'");
    ASSERT_TRUE(m);
    EXPECT_EQ(m->name, "x");
}

TEST(manifest, rejects_bad_input) {
    EXPECT_EQ(parse_manifest("id = ").error().code, errc::bad_format);
    EXPECT_FALSE(parse_manifest("version='1'\nkind='data'"));              // no id
    EXPECT_FALSE(parse_manifest("id='Bad Id'\nversion='1'\nkind='data'")); // bad id
    EXPECT_FALSE(parse_manifest("id='x'\nkind='data'"));                   // no version
    EXPECT_FALSE(parse_manifest("id='x'\nversion='1'"));                   // no kind
    EXPECT_FALSE(parse_manifest("id='x'\nversion='1'\nkind='exe'"));       // unknown kind
    EXPECT_FALSE(parse_manifest("id='x'\nversion='1'\nkind='data'\ndepends='y'"));
}

TEST(load_order, keeps_given_order_without_constraints) {
    auto r = resolve_load_order({mod("b"), mod("a"), mod("c")});
    ASSERT_TRUE(r);
    EXPECT_EQ(ids(*r), (std::vector<std::string>{"b", "a", "c"}));
}

TEST(load_order, dependencies_load_first) {
    auto a = mod("a");
    a.depends = {{"c", {}}};
    auto r = resolve_load_order({a, mod("b"), mod("c")});
    ASSERT_TRUE(r);
    EXPECT_EQ(ids(*r), (std::vector<std::string>{"b", "c", "a"}));
}

TEST(load_order, load_after_is_soft) {
    auto a = mod("a");
    a.load_after = {"b", "absent"};
    auto r = resolve_load_order({a, mod("b")});
    ASSERT_TRUE(r);
    EXPECT_EQ(ids(*r), (std::vector<std::string>{"b", "a"}));
}

TEST(load_order, reports_missing_dependency_and_version) {
    auto a = mod("a");
    a.depends = {{"b", {}}};
    EXPECT_EQ(resolve_load_order({a}).error().code, errc::not_found);
    a.depends = {{"b", {2, 0, 0}}};
    EXPECT_EQ(resolve_load_order({a, mod("b", "1.5")}).error().code, errc::invalid);
    EXPECT_TRUE(resolve_load_order({a, mod("b", "2.0")}));
}

TEST(load_order, reports_conflicts_cycles_and_duplicates) {
    auto a = mod("a");
    a.conflicts = {"b"};
    EXPECT_FALSE(resolve_load_order({a, mod("b")}));
    EXPECT_TRUE(resolve_load_order({a, mod("c")}));

    auto x = mod("x"), y = mod("y");
    x.depends = {{"y", {}}};
    y.depends = {{"x", {}}};
    auto cyc = resolve_load_order({x, y});
    ASSERT_FALSE(cyc);
    EXPECT_NE(cyc.error().message.find("cycle"), std::string::npos);

    EXPECT_FALSE(resolve_load_order({mod("a"), mod("a")}));
}

namespace {
struct greeter {
    virtual ~greeter() = default;
    virtual std::string greet() const = 0;
};
struct hello final : greeter {
    std::string greet() const override { return "hello"; }
};
struct shout final : greeter {
    explicit shout(std::unique_ptr<greeter> in) : in_(std::move(in)) {}
    std::string greet() const override { return in_->greet() + "!"; }
    std::unique_ptr<greeter> in_;
};
struct greeted {
    int n = 0;
};
} // namespace

TEST(context, attributes_registrations_to_the_loading_mod) {
    registry r;
    event_bus bus;
    context ctx(r, bus);
    module_fn base = [](context& c) { c.provide<greeter>(std::make_unique<hello>()); };
    module_fn loud = [](context& c) {
        c.decorate<greeter>([](auto b) { return std::make_unique<shout>(std::move(b)); });
        c.on<greeted>([](greeted& g) { ++g.n; });
    };
    ctx.as_mod("base", base);
    ctx.as_mod("loud", loud);
    EXPECT_EQ(service_ref<greeter>(r)->greet(), "hello!");
    EXPECT_EQ(r.chain<greeter>(), (std::vector<std::string>{"base", "loud"}));
    greeted g;
    bus.publish(g);
    EXPECT_EQ(g.n, 1);
    EXPECT_EQ(ctx.current_mod(), "");
}

#include "ext/mod_discovery.h"
#include "ext/mod_loader.h"

#include <filesystem>
#include <fstream>
#include <map>

TEST(player_mods, are_found_ordered_and_layered_whatever_their_kind) {
    namespace fs = std::filesystem;
    namespace ext = starspeed::ext;
    const fs::path dir = starspeed::test_files::temp_root() / "starspeed_player_mods_test";
    fs::remove_all(dir);
    auto write = [&](const std::string& rel, const std::string& text) {
        fs::create_directories((dir / rel).parent_path());
        std::ofstream(dir / rel) << text;
    };
    write("a/mod.toml", "id = \"a\"\nversion = \"1\"\nkind = \"data\"\nload_after = [\"b\"]\napi = 1\n");
    write("a/file.txt", "from a");
    write("b/mod.toml", "id = \"b\"\nversion = \"1\"\nkind = \"data\"\napi = 1\n");
    write("b/file.txt", "from b");
    write("b/only_b.txt", "b");
    // (The folder's name has no say in the order: this one sorts by its id, between the other two.)
    write("0/mod.toml",
          "id = \"aa\"\nversion = \"1\"\nkind = \"lua\"\nexperimental = true\napi = 1\n");
    write("0/scripted.txt", "s");

    auto found = ext::find_player_mods(dir);
    ASSERT_TRUE(found) << found.error().message;
    const auto ids = [](const ext::player_mods& mods) {
        std::vector<std::string> out;
        for (const auto& m : mods.mods)
            out.push_back(m.manifest.id);
        return out;
    };
    EXPECT_EQ(ids(*found), (std::vector<std::string>{"aa", "b", "a"}));
    EXPECT_TRUE(found->not_enabled.empty());
    EXPECT_TRUE(found->mods[0].manifest.experimental);
    EXPECT_EQ(found->mods[2].manifest.api, 1);
    starspeed::vfs::vfs files;
    ASSERT_TRUE(ext::mount_player_mods(files, *found));
    EXPECT_EQ(files.origin("file.txt"), "mod:a"); // the later mod wins
    EXPECT_EQ(files.origin("only_b.txt"), "mod:b");
    EXPECT_EQ(files.origin("scripted.txt"), "mod:aa");

    // The settings' list picks what is loaded: only the mods named, none for an empty list; an absent name fails.
    auto one = ext::find_player_mods(dir, std::vector<std::string>{"b"});
    ASSERT_TRUE(one) << one.error().message;
    EXPECT_EQ(ids(*one), (std::vector<std::string>{"b"}));
    EXPECT_EQ(one->not_enabled, (std::vector<std::string>{"a", "aa"}));
    auto none = ext::find_player_mods(dir, std::vector<std::string>{});
    ASSERT_TRUE(none);
    EXPECT_TRUE(none->mods.empty());
    EXPECT_FALSE(ext::find_player_mods(dir, std::vector<std::string>{"absent"}));
    EXPECT_FALSE(ext::find_player_mods(dir / "nowhere", std::vector<std::string>{"b"}));
    const auto nowhere = ext::find_player_mods(dir / "nowhere");
    ASSERT_TRUE(nowhere);
    EXPECT_TRUE(nowhere->mods.empty());

    write("bad/mod.toml", "id = ");
    const auto bad = ext::find_player_mods(dir);
    ASSERT_FALSE(bad);
    EXPECT_NE(bad.error().message.find("mod.toml"), std::string::npos);
    fs::remove_all(dir);
}

TEST(mod_manifest, refuses_an_api_or_experimental_of_the_wrong_kind) {
    const std::string start = "id = \"a\"\nversion = \"1\"\nkind = \"data\"\n";
    for (const char* line : {"api = \"1\"", "api = -1", "api = 1.5", "experimental = 1"})
        EXPECT_FALSE(starspeed::ext::parse_manifest(start + line)) << line;
}

TEST(mod_discovery, refuses_a_mod_to_be_loaded_that_names_no_interface_the_program_has) {
    namespace fs = std::filesystem;
    namespace ext = starspeed::ext;
    const auto dir = starspeed::test_files::temp_root() / "starspeed_mod_api_test";
    fs::remove_all(dir);
    fs::create_directories(dir / "old");
    const auto write = [&](const std::string& lines) {
        std::ofstream(dir / "old" / "mod.toml")
            << "id = \"old\"\nversion = \"1\"\nkind = \"data\"\n"
            << lines;
    };
    for (const char* lines : {"", "api = 0\n", "api = 2\n"}) {
        write(lines);
        const auto found = ext::find_player_mods(dir);
        ASSERT_FALSE(found) << lines;
        EXPECT_NE(found.error().message.find("mod 'old'"), std::string::npos)
            << found.error().message;
        EXPECT_NE(found.error().message.find("'api = 1'"), std::string::npos)
            << found.error().message;
    }
    // (One not to be loaded stops nothing.)
    write("");
    EXPECT_TRUE(ext::find_player_mods(dir, std::vector<std::string>{}));
    write("depends = [\"starspeed.hyperspeed\"]\n");
    EXPECT_TRUE(ext::find_player_mods(
        dir, std::nullopt, {},
        {{"starspeed.common", "starspeed.hyperspeed"}, {"starspeed.common"}}));
    write("api = 1\n");
    EXPECT_TRUE(ext::find_player_mods(dir));
    fs::remove_all(dir);
}

TEST(built_in_names, are_read_where_a_mod_names_what_it_needs) {
    const std::string start = "id = \"a\"\nversion = \"1\"\nkind = \"data\"\n";
    const auto m = parse_manifest(start + "depends = [\"starspeed.hyperspeed\"]");
    ASSERT_TRUE(m) << m.error().message;
    EXPECT_EQ(m->depends.front().id, "starspeed.hyperspeed");
    for (const char* bad : {"depends = [\"starspeed.hyperspeed >= 1\"]", "depends = [\"other.thing\"]",
                            "depends = [\"starspeed.\"]", "depends = [\"starspeed.a.b\"]"})
        EXPECT_FALSE(parse_manifest(start + bad)) << bad;
    EXPECT_FALSE(parse_manifest("id = \"starspeed.a\"\nversion = \"1\"\nkind = \"data\""));
}

TEST(built_in_names, leave_out_the_mods_that_are_for_another_game) {
    namespace fs = std::filesystem;
    namespace ext = starspeed::ext;
    const auto dir = starspeed::test_files::temp_root() / "starspeed_builtin_names_test";
    fs::remove_all(dir);
    const auto write = [&](const std::string& id, const std::string& lines) {
        fs::create_directories(dir / id);
        std::ofstream(dir / id / "mod.toml")
            << "id = \"" << id << "\"\nversion = \"1\"\nkind = \"data\"\napi = 1\n"
            << lines;
    };
    write("both", "depends = [\"starspeed.common\"]\nload_after = [\"starspeed.hyperspeed\"]\n");
    write("second", "depends = [\"starspeed.hyperspeed\"]\n");
    write("not-first", "conflicts = [\"starspeed.lightspeed\"]\n");
    // (What needs a mod left out is left out too, however far; its other needs are not asked about.)
    write("on-second", "depends = [\"second\"]\n");
    write("a-on-that", "depends = [\"on-second\"]\n");
    // (A mod left out conflicts with nothing.)
    write("rival", "depends = [\"starspeed.hyperspeed\"]\nconflicts = [\"both\"]\n");
    const ext::builtin_names first{{"starspeed.common", "starspeed.lightspeed", "starspeed.hyperspeed"},
                                   {"starspeed.common", "starspeed.lightspeed"}};
    const auto found = ext::find_player_mods(dir, std::nullopt, {}, first);
    ASSERT_TRUE(found) << found.error().message;
    ASSERT_EQ(found->mods.size(), 1u);
    EXPECT_EQ(found->mods.front().manifest.id, "both");
    std::map<std::string, std::string> why;
    for (const auto& m : found->left_out)
        why[m.id] = m.reason;
    EXPECT_EQ(why, (std::map<std::string, std::string>{{"second", "needs starspeed.hyperspeed"},
                                                       {"not-first", "conflicts with starspeed.lightspeed"},
                                                       {"on-second", "needs second"},
                                                       {"a-on-that", "needs on-second"},
                                                       {"rival", "needs starspeed.hyperspeed"}}));
    // For the other game they all want to load, and then the conflict between two of them stops it.
    const ext::builtin_names second{first.known, {"starspeed.common", "starspeed.hyperspeed"}};
    EXPECT_FALSE(ext::find_player_mods(dir, std::nullopt, {}, second));
    fs::remove_all(dir / "rival");
    const auto there = ext::find_player_mods(dir, std::nullopt, {}, second);
    ASSERT_TRUE(there) << there.error().message;
    EXPECT_EQ(there->mods.size(), 5u);
    EXPECT_TRUE(there->left_out.empty());
    // A name that is no module of the program is an error.
    write("typo", "depends = [\"starspeed.hyperspede\"]\n");
    const auto typo = ext::find_player_mods(dir, std::nullopt, {}, second);
    ASSERT_FALSE(typo);
    EXPECT_NE(typo.error().message.find("starspeed.hyperspede"), std::string::npos);
    fs::remove_all(dir);
}

TEST(built_in_names, are_checked_by_the_loader) {
    namespace ext = starspeed::ext;
    ext::registry services;
    ext::event_bus events;
    ext::context context(services, events);
    ext::module_loader loader;
    loader.register_builtin("starspeed.common", [](ext::context&) {});
    auto wants = mod("a");
    wants.depends = {{"starspeed.common", {}}};
    ASSERT_TRUE(loader.load({"starspeed.common"}, {wants}, context));
    wants.depends = {{"starspeed.hyperspeed", {}}};
    EXPECT_FALSE(loader.load({"starspeed.common"}, {wants}, context));
    auto against = mod("b");
    against.conflicts = {"starspeed.common"};
    EXPECT_FALSE(loader.load({"starspeed.common"}, {against}, context));
}
