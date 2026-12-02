// A module's own section of the saved game: it is registered by name and version, written with the
// game, read back, reset by a new game, and a section that is missing, newer, unknown or unreadable
// is handled as the rules say.
#include "ext/registry.h"
#include "games/common/campaign/campaign.h"
#include "games/common/hooks/save_sections.h"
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
namespace hooks = starspeed::games::hooks;

/// A section that keeps a counter, as a module's state, and says what was done to it.
class counter_section final : public hooks::save_section {
public:
    explicit counter_section(std::string name, int version = 2,
                             hooks::section_missing missing = hooks::section_missing::defaults)
        : name_(std::move(name)), version_(version), missing_(missing) {}
    std::string_view name() const override { return name_; }
    int version() const override { return version_; }
    hooks::section_missing when_missing() const override { return missing_; }
    json write() const override { return {{"count", count}, {"note", note}}; }
    std::string read(const json& data, int version) override {
        read_version = version;
        if (!data.is_object() || !data.contains("count") || !data.at("count").is_number_integer())
            return "the count is not a whole number";
        count = data.at("count").get<int>();
        note = data.value("note", std::string());
        ++reads;
        return {};
    }
    void reset() override {
        count = 0;
        note.clear();
        ++resets;
    }

    int count = 0;
    std::string note;
    int read_version = 0, reads = 0, resets = 0;

private:
    std::string name_;
    int version_;
    hooks::section_missing missing_;
};

/// The fixture pack's game, started.
struct started {
    vfs::vfs files;
    std::filesystem::path dir;
    core::result<games::pack::loaded_pack> loaded = core::fail(core::errc::not_found, "not loaded");
    explicit started(const char* name) {
        auto source =
            vfs::directory_source::open(std::string(STARSPEED_SOURCE_DIR) + "/tests/fixtures/pack");
        EXPECT_TRUE(source);
        files.mount("pack", std::move(*source));
        dir = starspeed::test_files::temp_root() / name;
        std::filesystem::remove_all(dir);
        std::filesystem::create_directories(dir);
        loaded = games::pack::load_pack(files, dir);
        EXPECT_TRUE(loaded) << (loaded ? "" : loaded.error().message);
    }
    games::common::campaign& game() { return *loaded->campaign; }
    hooks::save_sections& sections() {
        return *ext::service_ref<hooks::save_sections>(game().services());
    }
    /// The saved document of the game now.
    json save(const char* file = "saved.json") {
        const auto result = game().save_to(dir / file);
        EXPECT_TRUE(result) << (result ? "" : result.error().message);
        std::ifstream in(dir / file);
        return json::parse(in);
    }
    /// What loading a changed document says (empty: it was read).
    std::string load(const json& doc) {
        std::ofstream(dir / "changed.json") << doc.dump();
        const auto result = game().load_from(dir / "changed.json");
        return result ? std::string() : result.error().message;
    }
};

} // namespace

TEST(save_sections, a_module_registers_a_section_and_the_game_writes_and_reads_it_back) {
    started g("starspeed_sections_round");
    ASSERT_TRUE(g.loaded);
    auto counter = std::make_shared<counter_section>("tally.count");
    ASSERT_EQ(g.sections().add(counter), "");
    g.game().begin_new_game(1);
    counter->count = 7;
    counter->note = "seven";
    const auto doc = g.save();
    ASSERT_TRUE(doc.contains("sections"));
    EXPECT_EQ(doc.at("sections").at("tally.count").at("version"), 2);
    EXPECT_EQ(doc.at("sections").at("tally.count").at("data").at("count"), 7);
    // Changed since, and read back.
    counter->count = 3;
    counter->note = "three";
    counter->reads = 0;
    ASSERT_EQ(g.load(doc), "");
    EXPECT_EQ(counter->count, 7);
    EXPECT_EQ(counter->note, "seven");
    EXPECT_GE(counter->reads, 1); // (also tried once before the game is touched)
    EXPECT_EQ(counter->read_version, 2);
    // The saved game's hash has the section in it.
    const auto before = g.game().state_hash();
    counter->count = 8;
    EXPECT_NE(g.game().state_hash(), before);
}

TEST(save_sections, a_game_with_no_section_has_the_saved_game_it_always_had) {
    started g("starspeed_sections_none");
    ASSERT_TRUE(g.loaded);
    g.game().begin_new_game(1);
    EXPECT_FALSE(g.save().contains("sections"));
}

TEST(save_sections, a_new_game_puts_every_section_as_a_new_game_has_it) {
    started g("starspeed_sections_new");
    ASSERT_TRUE(g.loaded);
    auto counter = std::make_shared<counter_section>("tally.count");
    ASSERT_EQ(g.sections().add(counter), "");
    counter->count = 5;
    g.game().begin_new_game(1);
    EXPECT_EQ(counter->count, 0);
    EXPECT_GE(counter->resets, 1);
}

TEST(save_sections, an_older_version_is_read_and_told_its_version_and_a_newer_one_is_refused) {
    started g("starspeed_sections_version");
    ASSERT_TRUE(g.loaded);
    auto counter = std::make_shared<counter_section>("tally.count", 3);
    ASSERT_EQ(g.sections().add(counter), "");
    g.game().begin_new_game(1);
    auto doc = g.save();
    doc["sections"]["tally.count"]["version"] = 1;
    doc["sections"]["tally.count"]["data"] = {{"count", 11}};
    ASSERT_EQ(g.load(doc), "");
    EXPECT_EQ(counter->count, 11);
    EXPECT_EQ(counter->read_version, 1);
    doc["sections"]["tally.count"]["version"] = 4;
    const auto newer = g.load(doc);
    EXPECT_NE(newer.find("tally.count"), std::string::npos) << newer;
    EXPECT_NE(newer.find("version 4"), std::string::npos) << newer;
    doc["sections"]["tally.count"]["version"] = 0;
    EXPECT_NE(g.load(doc).find("tally.count"), std::string::npos);
    doc["sections"]["tally.count"] = 5;
    EXPECT_NE(g.load(doc).find("tally.count"), std::string::npos);
}

TEST(save_sections, a_missing_section_is_reset_or_refuses_the_load_as_it_says) {
    started g("starspeed_sections_missing");
    ASSERT_TRUE(g.loaded);
    auto soft = std::make_shared<counter_section>("soft.count");
    auto hard = std::make_shared<counter_section>("hard.count", 1, hooks::section_missing::refuse);
    ASSERT_EQ(g.sections().add(soft), "");
    g.game().begin_new_game(1);
    auto doc = g.save();
    soft->count = 9;
    // A saved game from before the module (no sections at all): its section is reset.
    auto old = doc;
    old.erase("sections");
    ASSERT_EQ(g.load(old), "");
    EXPECT_EQ(soft->count, 0);
    // A section the game cannot do without refuses the load, naming it, and the game is not
    // changed.
    ASSERT_EQ(g.sections().add(hard), "");
    const auto refused = g.load(doc);
    EXPECT_NE(refused.find("hard.count"), std::string::npos) << refused;
    doc["sections"]["hard.count"] = {{"version", 1}, {"data", {{"count", 2}}}};
    EXPECT_EQ(g.load(doc), "");
    EXPECT_EQ(hard->count, 2);
}

TEST(save_sections, a_section_nobody_registered_is_dropped_with_a_warning_and_not_saved_again) {
    started g("starspeed_sections_unknown");
    ASSERT_TRUE(g.loaded);
    auto counter = std::make_shared<counter_section>("tally.count");
    ASSERT_EQ(g.sections().add(counter), "");
    g.game().begin_new_game(1);
    auto doc = g.save();
    doc["sections"]["gone.module"] = {{"version", 1}, {"data", {{"x", 1}}}};
    testing::internal::CaptureStderr();
    ASSERT_EQ(g.load(doc), "");
    const auto told = testing::internal::GetCapturedStderr();
    EXPECT_NE(told.find("gone.module"), std::string::npos) << told;
    EXPECT_FALSE(g.save("again.json").at("sections").contains("gone.module"));
}

TEST(save_sections, a_section_that_cannot_read_what_it_holds_refuses_the_load_and_names_why) {
    started g("starspeed_sections_unreadable");
    ASSERT_TRUE(g.loaded);
    auto counter = std::make_shared<counter_section>("tally.count");
    ASSERT_EQ(g.sections().add(counter), "");
    g.game().begin_new_game(1);
    auto doc = g.save();
    doc["sections"]["tally.count"]["data"] = {{"count", "many"}};
    counter->count = 5;
    const auto hash = g.game().state_hash();
    const auto refused = g.load(doc);
    // (A refused load changes nothing: the game is as it was.)
    EXPECT_EQ(counter->count, 5);
    EXPECT_EQ(g.game().state_hash(), hash);
    EXPECT_NE(refused.find("tally.count"), std::string::npos) << refused;
    EXPECT_NE(refused.find("not a whole number"), std::string::npos) << refused;
}

TEST(save_sections, a_section_too_big_to_save_stops_the_save) {
    started g("starspeed_sections_big");
    ASSERT_TRUE(g.loaded);
    auto counter = std::make_shared<counter_section>("tally.count");
    ASSERT_EQ(g.sections().add(counter), "");
    g.game().begin_new_game(1);
    counter->note = std::string(hooks::save_section::largest_text + 1, 'x');
    const auto saved = g.game().save_to(g.dir / "big.json");
    ASSERT_FALSE(saved);
    EXPECT_NE(saved.error().message.find("tally.count"), std::string::npos);
}

TEST(save_sections, registering_refuses_what_is_not_a_section) {
    hooks::save_section_list list;
    EXPECT_NE(list.add(nullptr), "");
    EXPECT_NE(list.add(std::make_shared<counter_section>("")), "");
    EXPECT_NE(list.add(std::make_shared<counter_section>("Upper")), "");
    EXPECT_NE(list.add(std::make_shared<counter_section>("has space")), "");
    EXPECT_NE(list.add(std::make_shared<counter_section>(std::string(49, 'a'))), "");
    EXPECT_NE(list.add(std::make_shared<counter_section>("v0", 0)), "");
    EXPECT_NE(list.add(std::make_shared<counter_section>("v1001", 1001)), "");
    EXPECT_EQ(list.add(std::make_shared<counter_section>("fine.name_1")), "");
    EXPECT_NE(list.add(std::make_shared<counter_section>("fine.name_1")).find("already"),
              std::string::npos);
    for (std::size_t i = 1; i < hooks::save_sections::most; ++i)
        EXPECT_EQ(list.add(std::make_shared<counter_section>("s" + std::to_string(i))), "");
    EXPECT_NE(list.add(std::make_shared<counter_section>("one.more")), "");
    EXPECT_EQ(list.all().size(), hooks::save_sections::most);
}
