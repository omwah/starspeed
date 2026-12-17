// `starspeed-pack folders`: what it tells of files in the wrong folder, what --fix moves (and with
// what, and what it will not), the ledgers it changes, the folders it leaves alone, Git renames,
// and its exit codes.
#include "games/common/pack/pack_game.h"
#include "pack/pack_tool.h"
#include "temp_root.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <memory>
#include <nlohmann/json.hpp>
#include <sstream>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;
using namespace starspeed::tools::pack;
using json = nlohmann::json;

const fs::path source = STARSPEED_SOURCE_DIR;

std::string text_of(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void write(const fs::path& file, const std::string& text) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}

/// An empty folder of this test's.
fs::path fresh(const std::string& name) {
    const fs::path to = starspeed::test_files::temp_root() / ("folders_" + name);
    fs::remove_all(to);
    fs::create_directories(to);
    return to;
}

struct told {
    int status = 0;
    std::string out, err;
    bool says(const std::string& line) const {
        return ("\n" + out).find("\n" + line + "\n") != std::string::npos;
    }
};

told folders(const fs::path& dir, std::vector<std::string> more = {}) {
    std::vector<std::string> args = {"folders", dir.string()};
    args.insert(args.end(), more.begin(), more.end());
    std::ostringstream out, err;
    told t;
    t.status = run(args, out, err);
    t.out = out.str();
    t.err = err.str();
    return t;
}

const std::string speaker = json{{"kind", "speaker"},
                                 {"picture", "orrow.png"},
                                 {"at", {0, 0}},
                                 {"frames", json::array({{0, 0, 1, 1}})},
                                 {"loop", json::array({0})},
                                 {"ticks_a_frame", 7}}
                                .dump(1);
const std::string terrain = json{{"kind", "terrain"}, {"picture", "anvil.png"}, {"at", {0, 0}}}.dump(1);
const std::string sequence = R"({"steps": [{"wait": 70}]})";
const std::string set_file = R"({"format": 1, "bodies": [{"id": "tug", "model": "ships:1"}]})";

TEST(PackFolders, AClearPackSaysSoAndExitsZero) {
    const auto pack = fresh("clear");
    write(pack / "sequences/title.json", sequence);
    write(pack / "scenes/2d/orrow.json", speaker);
    write(pack / "scenes/3d/drive_out.json", set_file);
    const auto t = folders(pack);
    EXPECT_EQ(t.status, 0) << t.out;
    EXPECT_EQ(t.out, "folders: 0 to move, 0 unclear, 0 unknown, 0 unlike their place\n");
}

TEST(PackFolders, TellsEachFileInTheWrongFolderAndWhereItGoes) {
    const auto pack = fresh("tell");
    write(pack / "scenes/orrow.json", speaker);
    write(pack / "scenes/orrow.png", "picture");
    write(pack / "layouts/anvil.json", terrain);
    write(pack / "layouts/anvil.png", "picture"); // (a terrain's picture is beside it)
    write(pack / "scenes/3d/title.json", sequence);
    write(pack / "sequences/arrival.json", set_file);
    write(pack / "prices.json", R"({"species": [{"number": 2, "name": "Orrow"}]})");
    write(pack / "layouts/world.json", text_of(source / "games/long_ebb/rules/fight_world.json"));
    write(pack / "layouts/extra.json", R"({"space": [320, 200]})");
    write(pack / "content/stations.json", R"({"forge": {"bay": 1}})");
    write(pack / "layouts/talk.json", R"({"stations": 3})");
    const auto before = text_of(pack / "scenes/orrow.json");
    const auto t = folders(pack);
    EXPECT_EQ(t.status, 1);
    EXPECT_TRUE(t.says("error: scenes/orrow.json looks like a 2D scene (flip-book): move to "
                       "scenes/2d/orrow.json (with orrow.png)"))
        << t.out;
    EXPECT_TRUE(t.says("error: layouts/anvil.json looks like a 2D scene (terrain): move to "
                       "scenes/2d/anvil.json (with anvil.png)"))
        << t.out;
    EXPECT_TRUE(t.says("error: scenes/3d/title.json looks like a sequence: move to sequences/title.json"))
        << t.out;
    EXPECT_TRUE(t.says("error: sequences/arrival.json looks like a 3D scene: move to scenes/3d/arrival.json"))
        << t.out;
    EXPECT_TRUE(t.says("error: prices.json looks like the species: move to species.json")) << t.out;
    EXPECT_TRUE(t.says("error: layouts/world.json looks like the fights' world: move to rules/fight_world.json"))
        << t.out;
    EXPECT_NE(t.out.find("warning: layouts/extra.json fits "), std::string::npos) << t.out;
    EXPECT_TRUE(t.says("warning: content/stations.json: no run reads it, and it looks like no file "
                       "the program knows"))
        << t.out;
    EXPECT_TRUE(t.says("warning: layouts/talk.json does not look like the talk page's layout; its "
                       "reader will say why"))
        << t.out;
    EXPECT_TRUE(t.says("folders: 6 to move, 1 unclear, 1 unknown, 1 unlike their place")) << t.out;
    // (Without --fix nothing changes.)
    EXPECT_EQ(text_of(pack / "scenes/orrow.json"), before);
    EXPECT_FALSE(fs::exists(pack / "scenes/2d"));
}

TEST(PackFolders, UnclearAloneExitsOneAndIsNeverMoved) {
    const auto pack = fresh("unclear");
    write(pack / "layouts/extra.json", R"({"space": [320, 200]})");
    const auto t = folders(pack, {"--fix"});
    EXPECT_EQ(t.status, 1) << t.out;
    EXPECT_TRUE(fs::exists(pack / "layouts/extra.json"));
    // (A file nothing reads, and one unlike its place, are warnings that leave the status at 0.)
    fs::remove(pack / "layouts/extra.json");
    write(pack / "content/stations.json", R"({"forge": 1})");
    EXPECT_EQ(folders(pack).status, 0);
}

TEST(PackFolders, FoldersOfThePacksOwnAreLeftAloneUnlessAll) {
    const auto pack = fresh("own");
    write(pack / "tools/arrival.json", set_file);
    write(pack / "tools/notes.json", R"({"anything": 1})");
    write(pack / ".hidden/arrival.json", set_file);
    auto t = folders(pack);
    EXPECT_EQ(t.status, 0);
    EXPECT_EQ(t.out, "folders: 0 to move, 0 unclear, 0 unknown, 0 unlike their place\n");
    t = folders(pack, {"--all"});
    EXPECT_EQ(t.status, 0);
    EXPECT_EQ(t.out, "note: tools/arrival.json looks like a 3D scene: move to scenes/3d/arrival.json\n"
                     "folders: 0 to move, 0 unclear, 0 unknown, 0 unlike their place\n");
    t = folders(pack, {"--all", "--fix"});
    EXPECT_TRUE(fs::exists(pack / "tools/arrival.json"));
    EXPECT_FALSE(fs::exists(pack / "scenes"));
}

TEST(PackFolders, FixMovesTheFileAndItsPictureAndTheLedgersPaths) {
    const auto pack = fresh("fix");
    write(pack / "scenes/orrow.json", speaker);
    write(pack / "scenes/orrow.png", "the picture's bytes");
    write(pack / "sequences/arrival.json", set_file);
    const std::string assets = "[ledger]\nversion = 1\n\n[[file]]\npath = \"scenes/orrow.png\"\n"
                               "sha256 = \"00\"\n\n[[file]]\npath   =   \"scenes/orrow.json\"  # the scene\r\n"
                               "inputs = [\"scenes/orrow.json\"]\nnote = \"path = \\\"scenes/orrow.json\\\"\"\n";
    write(pack / "ASSETS.toml", assets);
    write(pack / "ledger/pictures.toml", "[[file]]\npath = \"scenes/orrow.png\"\n");
    write(pack / "extra.toml", "[[file]]\npath = \"scenes/orrow.json\"\n");
    write(pack / "tools/pictures.py", "# makes them\nout = 'scenes/orrow.png'\n\nopen('scenes/orrow.json')\n");
    const auto scene = text_of(pack / "scenes/orrow.json");
    const auto t = folders(pack, {"--fix", "--ledger", (pack / "extra.toml").string()});
    EXPECT_EQ(t.status, 0) << t.out;
    EXPECT_TRUE(t.says("moved scenes/orrow.json to scenes/2d/orrow.json (with orrow.png)")) << t.out;
    EXPECT_TRUE(t.says("moved sequences/arrival.json to scenes/3d/arrival.json")) << t.out;
    EXPECT_TRUE(t.says("note: also mentions scenes/orrow.json: tools/pictures.py:4")) << t.out;
    EXPECT_TRUE(t.says("note: also mentions scenes/orrow.png: tools/pictures.py:2")) << t.out;
    EXPECT_TRUE(t.says("ASSETS.toml: 2 paths changed")) << t.out;
    EXPECT_TRUE(t.says("ledger/pictures.toml: 1 path changed")) << t.out;
    EXPECT_TRUE(t.says("extra.toml: 1 path changed")) << t.out;
    EXPECT_TRUE(t.says("folders: 2 moved, 0 not moved, 0 unclear, 0 unknown, 0 unlike their place"))
        << t.out;
    // (The bytes are the same, at the new places; only the ledgers' path lines change.)
    EXPECT_EQ(text_of(pack / "scenes/2d/orrow.json"), scene);
    EXPECT_EQ(text_of(pack / "scenes/2d/orrow.png"), "the picture's bytes");
    EXPECT_EQ(text_of(pack / "scenes/3d/arrival.json"), set_file);
    EXPECT_FALSE(fs::exists(pack / "scenes/orrow.json"));
    EXPECT_FALSE(fs::exists(pack / "scenes/orrow.png"));
    EXPECT_FALSE(fs::exists(pack / "sequences/arrival.json"));
    std::string expected = assets;
    expected.replace(expected.find("\"scenes/orrow.png\""), 18, "\"scenes/2d/orrow.png\"");
    expected.replace(expected.find("\"scenes/orrow.json\"  #"), 19, "\"scenes/2d/orrow.json\"");
    EXPECT_EQ(text_of(pack / "ASSETS.toml"), expected);
    EXPECT_EQ(text_of(pack / "ledger/pictures.toml"), "[[file]]\npath = \"scenes/2d/orrow.png\"\n");
    EXPECT_EQ(text_of(pack / "extra.toml"), "[[file]]\npath = \"scenes/2d/orrow.json\"\n");
    // (Generators and notes are only told of.)
    EXPECT_NE(text_of(pack / "tools/pictures.py").find("'scenes/orrow.json'"), std::string::npos);
    // (And now the pack is clear.)
    EXPECT_EQ(folders(pack).status, 0);
}

TEST(PackFolders, ATargetThatIsThereRefusesThatFileAndTheRestMove) {
    const auto pack = fresh("exists");
    write(pack / "scenes/orrow.json", speaker);
    write(pack / "scenes/orrow.png", "picture");
    write(pack / "scenes/2d/orrow.json", speaker);
    write(pack / "scenes/3d/title.json", sequence);
    const auto t = folders(pack, {"--fix"});
    EXPECT_EQ(t.status, 1) << t.out;
    EXPECT_TRUE(t.says("not moved: scenes/2d/orrow.json exists")) << t.out;
    EXPECT_TRUE(t.says("moved scenes/3d/title.json to sequences/title.json")) << t.out;
    EXPECT_TRUE(fs::exists(pack / "scenes/orrow.json"));
    EXPECT_TRUE(fs::exists(pack / "scenes/orrow.png"));
    EXPECT_TRUE(fs::exists(pack / "sequences/title.json"));
}

TEST(PackFolders, APictureSharedWithAFileThatStaysRefusesBoth) {
    const auto pack = fresh("shared");
    // (Two scenes of one picture: one in the old folder, one in layouts/ that goes the same way;
    // and a third picture named by a scene that goes and a layout's file that stays.)
    write(pack / "scenes/orrow.json", speaker);
    write(pack / "scenes/orrow_b.json", speaker);
    write(pack / "scenes/orrow.png", "picture");
    write(pack / "layouts/anvil.json", terrain);
    write(pack / "layouts/anvil.png", "picture");
    write(pack / "layouts/talk.json", R"({"stations": 3, "picture": "anvil.png"})");
    const auto t = folders(pack, {"--fix"});
    // (The two that go together take their picture along.)
    EXPECT_TRUE(fs::exists(pack / "scenes/2d/orrow.json")) << t.out;
    EXPECT_TRUE(fs::exists(pack / "scenes/2d/orrow_b.json")) << t.out;
    EXPECT_TRUE(fs::exists(pack / "scenes/2d/orrow.png")) << t.out;
    EXPECT_TRUE(t.says("not moved: its picture anvil.png is also named by layouts/talk.json, which stays"))
        << t.out;
    EXPECT_TRUE(fs::exists(pack / "layouts/anvil.json"));
    EXPECT_TRUE(fs::exists(pack / "layouts/anvil.png"));
    EXPECT_EQ(t.status, 1);

    // (A scene that cannot go, its place being taken, keeps the picture, and so the scene that
    // shares it stays too.)
    const auto second = fresh("shared_taken");
    write(second / "scenes/a.json", speaker);
    write(second / "scenes/b.json", speaker);
    write(second / "scenes/orrow.png", "picture");
    write(second / "scenes/2d/b.json", "{}");
    const auto u = folders(second, {"--fix"});
    EXPECT_TRUE(u.says("not moved: scenes/2d/b.json exists")) << u.out;
    EXPECT_TRUE(u.says("not moved: its picture orrow.png is also named by scenes/b.json, which stays"))
        << u.out;
    EXPECT_TRUE(fs::exists(second / "scenes/a.json"));
    EXPECT_TRUE(fs::exists(second / "scenes/orrow.png"));
}

TEST(PackFolders, TwoFilesThatWouldGoToOnePlaceNeverReplaceOneAnother) {
    // (Two 3D scenes called arrival.json in two folders: the first goes, the second stays, and
    // the ledger names each where it is.)
    const auto pack = fresh("same_name");
    const std::string other_set = R"({"format": 1, "cameras": {"hero": {}}})";
    write(pack / "layouts/arrival.json", other_set);
    write(pack / "sequences/arrival.json", set_file);
    write(pack / "ASSETS.toml", "[[file]]\npath = \"layouts/arrival.json\"\n\n[[file]]\npath = "
                                "\"sequences/arrival.json\"\n");
    const auto t = folders(pack, {"--fix"});
    EXPECT_EQ(t.status, 1) << t.out;
    EXPECT_TRUE(t.says("moved layouts/arrival.json to scenes/3d/arrival.json")) << t.out;
    EXPECT_TRUE(t.says("not moved: scenes/3d/arrival.json is where layouts/arrival.json goes"))
        << t.out;
    EXPECT_TRUE(t.says("folders: 1 moved, 1 not moved, 0 unclear, 0 unknown, 0 unlike their place"))
        << t.out;
    EXPECT_EQ(text_of(pack / "scenes/3d/arrival.json"), other_set);
    EXPECT_EQ(text_of(pack / "sequences/arrival.json"), set_file);
    EXPECT_FALSE(fs::exists(pack / "layouts/arrival.json"));
    EXPECT_EQ(text_of(pack / "ASSETS.toml"), "[[file]]\npath = \"scenes/3d/arrival.json\"\n\n[[file]]\n"
                                             "path = \"sequences/arrival.json\"\n");

    // (A kind with one fixed place: two files that look like the species.)
    const auto fixed = fresh("same_home");
    const std::string species_a = R"({"species": [{"number": 2, "name": "A"}]})";
    const std::string species_b = R"({"species": [{"number": 3, "name": "B"}]})";
    write(fixed / "prices.json", species_a);
    write(fixed / "rules/species.json", species_b);
    const auto u = folders(fixed, {"--fix"});
    EXPECT_EQ(u.status, 1) << u.out;
    EXPECT_TRUE(u.says("moved prices.json to species.json")) << u.out;
    EXPECT_TRUE(u.says("not moved: species.json is where prices.json goes")) << u.out;
    EXPECT_EQ(text_of(fixed / "species.json"), species_a);
    EXPECT_EQ(text_of(fixed / "rules/species.json"), species_b);

    // (Two scenes from two folders whose pictures have one name: the second picture would land
    // on the first.)
    const auto pictures = fresh("same_picture");
    write(pictures / "scenes/orrow.json", speaker);
    write(pictures / "scenes/orrow.png", "first");
    write(pictures / "layouts/orrow_b.json", speaker);
    write(pictures / "layouts/orrow.png", "second");
    const auto v = folders(pictures, {"--fix"});
    EXPECT_EQ(v.status, 1) << v.out;
    EXPECT_TRUE(v.says("not moved: scenes/2d/orrow.png is where layouts/orrow.png goes") ||
                v.says("not moved: scenes/2d/orrow.png is where scenes/orrow.png goes"))
        << v.out;
    EXPECT_EQ(text_of(pictures / "scenes/2d/orrow.png"), "second"); // (layouts/ is judged first)
    EXPECT_EQ(text_of(pictures / "scenes/orrow.png"), "first");
    EXPECT_TRUE(fs::exists(pictures / "scenes/orrow.json"));
}

TEST(PackFolders, ABundledModIsATreeOfItsOwn) {
    const auto pack = fresh("mods");
    write(pack / "game.toml", "id = \"x\"\nname = \"X\"\napi = 1\nmods = [\"extra\"]\n");
    write(pack / "extra/mod.toml", "id = \"extra\"\n");
    write(pack / "extra/sequences/arrival.json", set_file);
    write(pack / "ASSETS.toml", "[[file]]\npath = \"extra/sequences/arrival.json\"\n");
    auto t = folders(pack);
    EXPECT_TRUE(t.says("error: extra/sequences/arrival.json looks like a 3D scene: move to "
                       "scenes/3d/arrival.json"))
        << t.out;
    t = folders(pack, {"--fix"});
    EXPECT_TRUE(t.says("moved extra/sequences/arrival.json to extra/scenes/3d/arrival.json")) << t.out;
    EXPECT_TRUE(fs::exists(pack / "extra/scenes/3d/arrival.json"));
    EXPECT_EQ(text_of(pack / "ASSETS.toml"), "[[file]]\npath = \"extra/scenes/3d/arrival.json\"\n");
    // (A mod given alone is judged the same.)
    write(pack / "extra/sequences/second.json", set_file);
    t = folders(pack / "extra");
    EXPECT_TRUE(t.says("error: sequences/second.json looks like a 3D scene: move to scenes/3d/second.json"))
        << t.out;
}

TEST(PackFolders, ExitCodesForBadCommandLines) {
    const auto pack = fresh("usage");
    EXPECT_EQ(folders(pack, {"--frobnicate"}).status, 2);
    EXPECT_EQ(folders(pack / "not_there").status, 2);
    EXPECT_EQ(folders(pack, {"--ledger", (pack / "no.toml").string()}).status, 2);
    std::ostringstream out, err;
    EXPECT_EQ(run({"folders"}, out, err), 2);
}

/// Runs a shell command line in a test (the tool itself starts git with no shell).
int shell(const std::string& line) {
#ifdef _WIN32
    return std::system(line.c_str());
#else
    return std::system((line + " > /dev/null 2>&1").c_str());
#endif
}

TEST(PackFolders, InAGitWorkTreeTheMovesAreRenames) {
    if (shell("git --version") != 0)
        GTEST_SKIP() << "git is not installed";
    const auto pack = fresh("git");
    write(pack / "scenes/orrow.json", speaker);
    write(pack / "scenes/orrow.png", "picture");
    const std::string git = "git -C \"" + pack.string() + "\" ";
    ASSERT_EQ(shell(git + "init -q"), 0);
    ASSERT_EQ(shell(git + "add -A"), 0);
    ASSERT_EQ(shell(git + "-c user.name=t -c user.email=t@t commit -q -m first"), 0);
    const auto t = folders(pack, {"--fix"});
    EXPECT_EQ(t.status, 0) << t.out;
    const auto status = pack / "status.txt";
    ASSERT_EQ(std::system((git + "status --porcelain > \"" + status.string() + "\"").c_str()), 0);
    const auto lines = text_of(status);
    EXPECT_NE(lines.find("R  scenes/orrow.json -> scenes/2d/orrow.json"), std::string::npos) << lines;
    EXPECT_NE(lines.find("R  scenes/orrow.png -> scenes/2d/orrow.png"), std::string::npos) << lines;
    EXPECT_EQ(lines.find("D "), std::string::npos) << lines;
}

TEST(PackFolders, OutsideGitTheMovesArePlainRenames) {
    const auto pack = fresh("plain");
    // (A temporary folder in no work tree, unless the machine's own is one.)
    if (shell("git -C \"" + pack.string() + "\" rev-parse --is-inside-work-tree") == 0)
        GTEST_SKIP() << "the temporary folder is in a Git work tree";
    write(pack / "sequences/arrival.json", set_file);
    const auto t = folders(pack, {"--fix"});
    EXPECT_EQ(t.status, 0) << t.out;
    EXPECT_EQ(text_of(pack / "scenes/3d/arrival.json"), set_file);
    EXPECT_FALSE(fs::exists(pack / ".git"));
}

TEST(PackFolders, TheLauncherRefusesAJsonFileLeftInScenesOfThePackOrOfAModOverIt) {
    namespace vfs = starspeed::vfs;
    namespace gp = starspeed::games::pack;
    vfs::vfs files;
    auto pack = std::make_unique<vfs::memory_source>();
    pack->add("game.toml", "id = \"p\"\nname = \"P\"\napi = 1\n");
    pack->add("scenes/2d/anvil.json", terrain);
    files.mount("game", std::move(pack));
    EXPECT_TRUE(gp::refuse_old_scenes(files));
    auto mod = std::make_unique<vfs::memory_source>();
    mod->add("scenes/orrow.json", speaker);
    mod->add("scenes/notes.json", R"({"anything": 1})");
    files.mount("mod:extra", std::move(mod));
    const auto refused = gp::refuse_old_scenes(files);
    ASSERT_FALSE(refused);
    EXPECT_EQ(refused.error().message,
              "mod extra: scenes/notes.json: picture scenes are in scenes/2d/ now: move it to "
              "scenes/2d/notes.json; 'starspeed-pack folders --fix <pack>' does it\n"
              "mod extra: scenes/orrow.json: picture scenes are in scenes/2d/ now: move it (and "
              "orrow.png) to scenes/2d/orrow.json; 'starspeed-pack folders --fix <pack>' does it");
    // (Starting the game is refused for it before anything else is read.)
    const auto loaded = gp::load_pack(files, fresh("launch_saves"));
    ASSERT_FALSE(loaded);
    EXPECT_EQ(loaded.error().message, refused.error().message);
}

TEST(PackFolders, TheLauncherLeavesOutAPlayersModWithAJsonFileInScenesAndWhatNeedsIt) {
    namespace ext = starspeed::ext;
    namespace gp = starspeed::games::pack;
    const auto root = fresh("left_out_mods");
    const auto mod = [&](const std::string& id, bool by_game, std::vector<std::string> needs = {}) {
        ext::found_mod m;
        m.manifest.id = id;
        for (auto& n : needs)
            m.manifest.depends.push_back({std::move(n), {}});
        m.dir = root / id;
        m.by_game = by_game;
        fs::create_directories(m.dir);
        return m;
    };
    ext::player_mods mods;
    mods.mods = {mod("bundled", true), mod("old", false), mod("needs_old", false, {"old"}),
                 mod("moved", false), mod("plain", false)};
    write(root / "bundled/scenes/orrow.json", speaker);
    write(root / "old/scenes/orrow.json", speaker);
    write(root / "old/scenes/notes.txt", "not a scene");
    write(root / "moved/scenes/2d/orrow.json", speaker);
    gp::leave_out_old_scene_mods(mods);
    std::vector<std::string> kept;
    for (const auto& m : mods.mods)
        kept.push_back(m.manifest.id);
    EXPECT_EQ(kept, (std::vector<std::string>{"bundled", "moved", "plain"}))
        << "the game's own are refused later, as a pack is";
    ASSERT_EQ(mods.left_out.size(), 2u);
    EXPECT_EQ(mods.left_out[0].id, "old");
    EXPECT_EQ(mods.left_out[0].reason,
              "has 2D scenes directly in scenes/: scenes/orrow.json: picture scenes are in "
              "scenes/2d/ now: move it (and orrow.png) to scenes/2d/orrow.json; 'starspeed-pack "
              "folders --fix <pack>' does it");
    EXPECT_EQ(mods.left_out[1].id, "needs_old");
    EXPECT_EQ(mods.left_out[1].reason, "needs old, which is left out");
    fs::remove_all(root);
}

} // namespace
