// Where a game may be saved: a game's `rules/saving.json` names its checkpoints and the pages
// inside them, a save made on a page resumes at its checkpoint and holds nothing only the page had,
// and the original games' rule is left as it is.
#include "games/common/campaign/campaign.h"
#include "games/common/campaign/game_data_files.h"
#include "games/common/hooks/game_data.h"
#include "games/common/hooks/save_points.h"
#include "games/common/pack/pack_game.h"
#include "temp_root.h"
#include "vfs/vfs.h"

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>

namespace {

using namespace starspeed;
using nlohmann::json;
namespace common = games::common;
using games::hooks::save_points;

/// What reading a text says: empty if it was read, else the refusal.
std::string refusal(const std::string& text, save_points* into = nullptr) {
    save_points scratch;
    try {
        games::hooks::read_save_points(json::parse(text), into ? *into : scratch);
    } catch (const std::exception& e) {
        return e.what();
    }
    return {};
}

const char* const file_text =
    R"({"checkpoints": ["chart", "system_page"], "inside": {"trade": "system_page", "talk": "system_page"}})";

/// The same, with a page inside the chart (which the fixture pack can make).
const char* const chart_file_text =
    R"({"checkpoints": ["chart", "system_page"], "inside": {"trade": "chart"}})";

/// The fixture pack, with a `rules/saving.json` of this text if one is given, started.
struct saving_game {
    vfs::vfs files;
    std::filesystem::path dir;
    core::result<games::pack::loaded_pack> loaded = core::fail(core::errc::not_found, "not loaded");
    saving_game(const char* name, const char* saving) {
        namespace fs = std::filesystem;
        dir = starspeed::test_files::temp_root() / name;
        fs::remove_all(dir);
        fs::create_directories(dir / "saves");
        fs::copy(std::string(STARSPEED_SOURCE_DIR) + "/tests/fixtures/pack", dir / "pack",
                 fs::copy_options::recursive);
        if (saving) {
            fs::create_directories(dir / "pack" / "rules");
            std::ofstream(dir / "pack" / "rules" / "saving.json") << saving;
        }
        auto source = vfs::directory_source::open((dir / "pack").string());
        EXPECT_TRUE(source);
        if (source)
            files.mount("pack", std::move(*source));
        loaded = games::pack::load_pack(files, dir / "saves");
    }
    common::campaign* game() { return loaded ? loaded->campaign.get() : nullptr; }
};

} // namespace

TEST(save_points,
     a_file_names_the_checkpoints_the_pages_inside_them_and_where_a_save_elsewhere_resumes) {
    save_points read;
    ASSERT_EQ(refusal(file_text, &read), "");
    EXPECT_TRUE(read.declared);
    EXPECT_EQ(read.checkpoints, (std::vector<std::string>{"chart", "system_page"}));
    EXPECT_EQ(read.inside.at("trade"), "system_page");
    EXPECT_TRUE(read.allows("chart"));
    EXPECT_TRUE(read.allows("trade"));
    EXPECT_FALSE(read.allows("cockpit"));
    EXPECT_EQ(read.resume_for("system_page"), "system_page");
    EXPECT_EQ(read.resume_for("talk"), "system_page");
    EXPECT_EQ(read.resume_for("cockpit"), ""); // (not a place the game may be saved)
    // A game that said nothing allows what the originals' rule allows, and records nothing.
    const save_points none;
    EXPECT_TRUE(none.allows("anything"));
    EXPECT_EQ(none.resume_for("anything"), "");
    save_points said;
    ASSERT_EQ(refusal(R"({"checkpoints": ["a", "b"], "refusal": "NOT HERE"})", &said), "");
    EXPECT_EQ(said.refusal, "NOT HERE");
}

TEST(save_points, a_bad_file_is_refused_naming_the_place_and_changes_nothing) {
    const auto contains = [](const std::string& text, const char* what) {
        return text.find(what) != std::string::npos;
    };
    EXPECT_TRUE(contains(refusal("[]"), "object"));
    EXPECT_TRUE(contains(refusal(R"({"checkpoints": ["a"], "elsewhere": 1})"), "elsewhere"));
    EXPECT_TRUE(contains(refusal("{}"), "checkpoints"));
    EXPECT_TRUE(contains(refusal(R"({"checkpoints": []})"), "checkpoints"));
    EXPECT_TRUE(contains(refusal(R"({"checkpoints": "chart"})"), "checkpoints"));
    EXPECT_TRUE(contains(refusal(R"({"checkpoints": ["chart", "chart"]})"), "twice"));
    EXPECT_TRUE(contains(refusal(R"({"checkpoints": ["Chart"]})"), "plain name"));
    EXPECT_TRUE(contains(refusal(R"({"checkpoints": [3]})"), "plain name"));
    EXPECT_TRUE(contains(refusal(R"({"checkpoints": ["a"], "inside": {"b": "c"}})"), "\"c\""));
    EXPECT_TRUE(
        contains(refusal(R"({"checkpoints": ["a"], "inside": {"a": "a"}})"), "checkpoint itself"));
    EXPECT_TRUE(contains(refusal(R"({"checkpoints": ["a"], "inside": []})"), "inside"));
    EXPECT_TRUE(contains(refusal(R"({"checkpoints": ["a"], "resume": "a"})"), "resume"));
    EXPECT_TRUE(contains(refusal(R"({"checkpoints": ["a"], "refusal": ""})"), "refusal"));
    EXPECT_TRUE(contains(refusal(R"({"checkpoints": ["a"], "refusal": 3})"), "refusal"));
    json many = {{"checkpoints", json::array()}};
    for (int i = 0; i <= static_cast<int>(save_points::most_names); ++i)
        many["checkpoints"].push_back("s" + std::to_string(i));
    EXPECT_TRUE(contains(refusal(many.dump()), "checkpoints"));
    // A refusal leaves what was read before as it was.
    save_points kept;
    ASSERT_EQ(refusal(file_text, &kept), "");
    const auto before = kept;
    EXPECT_NE(refusal(R"({"checkpoints": ["x"], "resume": "y"})", &kept), "");
    EXPECT_EQ(kept, before);
}

TEST(save_points, a_data_file_gives_them_and_a_mod_cannot_change_them) {
    games::hooks::game_data data;
    ASSERT_TRUE(common::add_game_data(data, common::saving_file, file_text));
    EXPECT_TRUE(data.saving.is_checkpoint("chart"));
    const auto refused = common::add_game_data(data, common::saving_file, R"({"checkpoints": []})");
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("rules/saving.json"), std::string::npos);
    EXPECT_TRUE(data.saving.is_checkpoint("chart")); // (as it was)
    EXPECT_FALSE(common::add_game_data(data, common::saving_file, std::string(9000, ' ')));
}

TEST(save_points, a_game_whose_file_names_a_screen_it_does_not_have_does_not_start) {
    saving_game nowhere("starspeed_save_points_nowhere", R"({"checkpoints": ["nowhere"]})");
    ASSERT_FALSE(nowhere.loaded);
    EXPECT_NE(nowhere.loaded.error().message.find("nowhere"), std::string::npos);
    saving_game page("starspeed_save_points_page",
                     R"({"checkpoints": ["chart"], "inside": {"harbour": "chart"}})");
    ASSERT_FALSE(page.loaded);
    EXPECT_NE(page.loaded.error().message.find("harbour"), std::string::npos);
    saving_game fine("starspeed_save_points_fine", file_text);
    EXPECT_TRUE(fine.loaded) << fine.loaded.error().message;
}

TEST(save_points, a_save_made_on_a_page_resumes_at_its_checkpoint) {
    saving_game g("starspeed_save_points_resume", chart_file_text);
    ASSERT_NE(g.game(), nullptr) << g.loaded.error().message;
    auto& game = *g.game();
    ASSERT_NE(game.begin_new_game(1), nullptr);
    const auto systems = games::systems_in_file_order(game.world());
    ASSERT_GE(systems.size(), 3u);
    const auto file = g.dir / "saves" / "page.json";
    // On a page inside the chart: the game is saved, and resumes at the chart, with the system the
    // page was about.
    games::hooks::screen_args args;
    args.system = systems[2];
    args.numbers["kind"] = 2;
    ASSERT_TRUE(game.save_from("trade", args, file));
    json doc;
    {
        std::ifstream in(file);
        doc = json::parse(in);
    }
    ASSERT_TRUE(doc.contains("resume"));
    EXPECT_EQ(doc.at("resume").at("screen"), "chart");
    EXPECT_EQ(doc.at("resume").at("system"), 2);
    EXPECT_EQ(doc.at("resume").at("numbers").at("kind"), 2);
    testing::internal::CaptureStderr();
    const auto loaded = game.load_from(file);
    const auto told = testing::internal::GetCapturedStderr();
    ASSERT_TRUE(loaded) << loaded.error().message;
    ASSERT_NE(*loaded, nullptr);
    EXPECT_EQ(told, "") << told; // (it was made as asked, not fallen back from)
    EXPECT_EQ((*loaded)->name(), "chart");
    // A save made at a checkpoint resumes there; one the game cannot make is told of, and the game
    // opens as a loaded game does.
    ASSERT_TRUE(game.save_from("system_page", {}, file));
    {
        std::ifstream in(file);
        EXPECT_EQ(json::parse(in).at("resume").at("screen"), "system_page");
    }
    testing::internal::CaptureStderr();
    const auto fallen = game.load_from(file);
    EXPECT_NE(testing::internal::GetCapturedStderr().find("system_page"), std::string::npos);
    ASSERT_TRUE(fallen);
    ASSERT_NE(*fallen, nullptr);
    // Saving where it is not allowed is refused, naming the screen, and writes nothing.
    std::filesystem::remove(file);
    const auto refused = game.save_from("cockpit", {}, file);
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("cockpit"), std::string::npos);
    EXPECT_FALSE(std::filesystem::exists(file));
    EXPECT_TRUE(game.may_save_on("system_page"));
    EXPECT_TRUE(game.may_save_on("trade"));
    EXPECT_FALSE(game.may_save_on("cockpit"));
    // A plain save has no resume, and the next save made without a page has none left over.
    ASSERT_TRUE(game.save_to(file));
    std::ifstream in(file);
    EXPECT_FALSE(json::parse(in).contains("resume"));
}

TEST(save_points,
     a_resume_the_game_cannot_honour_is_refused_and_one_that_cannot_be_made_is_told_of) {
    saving_game g("starspeed_save_points_refuse", chart_file_text);
    ASSERT_NE(g.game(), nullptr) << g.loaded.error().message;
    auto& game = *g.game();
    game.begin_new_game(1);
    const auto file = g.dir / "saves" / "base.json";
    ASSERT_TRUE(game.save_from("chart", {}, file));
    json base;
    {
        std::ifstream in(file);
        base = json::parse(in);
    }
    const auto loads = [&](json changed) {
        const auto path = g.dir / "saves" / "changed.json";
        std::ofstream(path) << changed.dump();
        const auto result = game.load_from(path);
        return result ? std::string() : result.error().message;
    };
    auto elsewhere = base;
    elsewhere["resume"]["screen"] = "cockpit";
    EXPECT_NE(loads(elsewhere).find("cockpit"), std::string::npos);
    auto shape = base;
    shape["resume"] = 3;
    EXPECT_NE(loads(shape).find("resume"), std::string::npos);
    auto number = base;
    number["resume"]["numbers"] = {{"species", 1.5}};
    EXPECT_NE(loads(number).find("species"), std::string::npos);
    auto place = base;
    place["resume"]["system"] = -1;
    EXPECT_NE(loads(place).find("system"), std::string::npos);
    auto long_word = base;
    long_word["resume"]["texts"] = {{"table", std::string(100, 'x')}};
    EXPECT_NE(loads(long_word).find("table"), std::string::npos);
    EXPECT_EQ(loads(base), "");
    // A game that declared no places has no resume to honour.
    saving_game plain("starspeed_save_points_plain", nullptr);
    ASSERT_NE(plain.game(), nullptr);
    plain.game()->begin_new_game(1);
    const auto plain_file = plain.dir / "saves" / "plain.json";
    ASSERT_TRUE(plain.game()->save_from("anything", {}, plain_file));
    std::ifstream in(plain_file);
    EXPECT_FALSE(json::parse(in).contains("resume"));
    std::filesystem::copy_file(file, plain.dir / "saves" / "from_other.json");
    const auto taken = plain.game()->load_from(plain.dir / "saves" / "from_other.json");
    ASSERT_FALSE(taken);
    EXPECT_NE(taken.error().message.find("resume"), std::string::npos) << taken.error().message;
}
