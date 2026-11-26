#include "ext/context.h"
#include "ext/load_order.h"
#include "ext/mod_manifest.h"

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

#include "ext/data_mods.h"

#include <filesystem>
#include <fstream>

TEST(data_mods, layers_data_mods_in_load_order_and_skips_other_kinds) {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "starspeed_data_mods_test";
    fs::remove_all(dir);
    auto write = [&](const std::string& rel, const std::string& text) {
        fs::create_directories((dir / rel).parent_path());
        std::ofstream(dir / rel) << text;
    };
    write("a/mod.toml", "id = \"a\"\nversion = \"1\"\nkind = \"data\"\nload_after = [\"b\"]\n");
    write("a/file.txt", "from a");
    write("b/mod.toml", "id = \"b\"\nversion = \"1\"\nkind = \"data\"\n");
    write("b/file.txt", "from b");
    write("b/only_b.txt", "b");
    write("scripted/mod.toml", "id = \"scripted\"\nversion = \"1\"\nkind = \"lua\"\n");

    starspeed::vfs::vfs files;
    auto layered = starspeed::ext::mount_data_mods(files, dir);
    ASSERT_TRUE(layered) << layered.error().message;
    EXPECT_EQ(layered->mounted, (std::vector<std::string>{"b", "a"}));
    EXPECT_EQ(layered->skipped, (std::vector<std::string>{"scripted"}));
    EXPECT_EQ(files.origin("file.txt"), "mod:a");     // the later mod wins
    EXPECT_EQ(files.origin("only_b.txt"), "mod:b");

    // The settings' list picks what is loaded: only the mods named, none for an empty list; an absent name fails.
    starspeed::vfs::vfs picked;
    auto one = starspeed::ext::mount_data_mods(picked, dir, std::vector<std::string>{"b"});
    ASSERT_TRUE(one) << one.error().message;
    EXPECT_EQ(one->mounted, (std::vector<std::string>{"b"}));
    EXPECT_TRUE(one->skipped.empty());
    EXPECT_EQ(picked.origin("file.txt"), "mod:b");
    starspeed::vfs::vfs nothing;
    auto none = starspeed::ext::mount_data_mods(nothing, dir, std::vector<std::string>{});
    ASSERT_TRUE(none);
    EXPECT_TRUE(none->mounted.empty());
    EXPECT_FALSE(starspeed::ext::mount_data_mods(nothing, dir, std::vector<std::string>{"absent"}));
    EXPECT_FALSE(starspeed::ext::mount_data_mods(nothing, dir / "nowhere", std::vector<std::string>{"b"}));
    fs::remove_all(dir);
}
