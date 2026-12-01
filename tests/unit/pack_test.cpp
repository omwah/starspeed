// A game whose content is made in code starts and reaches its chart without asking for any file
// of an original game.
#include "games/common/campaign/campaign.h"
#include "games/common/supply/content_source.h"
#include "vfs/vfs.h"

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <vector>

namespace {

using namespace starspeed;
using games::supply::content_source;

/// A content source with nothing but what a chart needs: a small cluster and a font.
class code_content final : public content_source {
public:
    const content::string_table& strings() const override { return strings_; }
    const games::supply::cockpit_content& cockpit() const override { return cockpit_; }
    const games::supply::fight_words& fight() const override { return fight_; }
    const games::supply::world_names& names() const override { return names_; }
    const games::supply::screen_words& screens() const override { return screens_; }
    const games::supply::opening_content& opening() const override { return opening_; }
    const games::supply::ending_content& ending() const override { return ending_; }
    const games::supply::ship_tables& ships() const override { return ships_; }
    const games::supply::trade_content& trading() const override { return trade_; }
    const std::optional<games::supply::engine_room_content>& engine_room() const override {
        return room_;
    }
    const games::supply::translator_content& translator() const override { return translator_; }
    std::shared_ptr<const content::image> picture(std::string_view) const override {
        return nullptr;
    }
    std::shared_ptr<const formats::pan_file> animation(std::string_view) const override {
        return nullptr;
    }
    std::shared_ptr<const formats::model_catalog> model_set(std::string_view) const override {
        return nullptr;
    }
    bool has_models(std::string_view) const override { return false; }
    std::optional<formats::palette_range> colours(std::string_view) const override {
        return std::nullopt;
    }
    core::result<std::vector<content::font>> fonts(std::string_view) const override {
        content::font font;
        font.first_char = 32, font.glyph_count = 1, font.height = 1, font.fixed_width = 1;
        font.glyphs.assign(1, std::vector<std::uint8_t>{0});
        return std::vector<content::font>{font, font};
    }
    std::optional<core::result<content::cluster>> cluster(int number) const override {
        if (number != 1)
            return std::nullopt;
        content::cluster made;
        for (int i = 0; i < 3; ++i) {
            content::star_system system;
            system.name = "Star " + std::to_string(i);
            system.x = static_cast<std::int16_t>(100 * i), system.y = 50, system.z = 10;
            system.species = i == 0 ? 1 : 0;
            system.trailer[5] = i == 0 ? 2 : 0xFF;
            made.systems.push_back(system);
        }
        return made;
    }
    bool has_cluster(int number) const override { return number == 1; }
    std::optional<core::result<formats::dialog_bin>> dialogue(std::string_view) const override {
        return std::nullopt;
    }
    std::optional<std::vector<std::string>> text_pages(std::string_view) const override {
        return std::nullopt;
    }
    std::optional<std::vector<std::string>> ending_words() const override { return std::nullopt; }

private:
    content::string_table strings_;
    games::supply::cockpit_content cockpit_;
    games::supply::fight_words fight_;
    games::supply::world_names names_;
    games::supply::screen_words screens_;
    games::supply::opening_content opening_;
    games::supply::ending_content ending_;
    games::supply::ship_tables ships_;
    games::supply::trade_content trade_;
    std::optional<games::supply::engine_room_content> room_;
    games::supply::translator_content translator_;
};

} // namespace

TEST(game_in_code, reaches_its_chart_without_asking_for_an_original) {
    vfs::vfs files; // (nothing mounted: there are no original files, and no mods)
    std::vector<vfs::file_read> reads;
    files.log_reads(&reads);
    games::common::campaign::start from;
    from.build_id = "in_code";
    from.data.program.conversations.clear(); // (the game has no conversations)
    from.content = std::make_unique<code_content>();
    auto loaded = games::common::campaign::load_with(
        files, std::filesystem::temp_directory_path() / "starspeed_in_code_test", std::move(from));
    ASSERT_TRUE(loaded) << loaded.error().message;

    const auto screen = (*loaded)->begin_new_game(1);
    ASSERT_TRUE(screen);
    EXPECT_EQ(screen->name(), "chart");
    EXPECT_EQ((*loaded)->world().view<games::star_system_info>().size(), 3u);
    // (A game that is not an original's reads nothing of one: the log has no file at all.)
    for (const auto& read : reads)
        ADD_FAILURE() << "asked for " << read.path;
}

TEST(game_in_code, has_no_saved_game_of_an_original_unless_it_says_so) {
    namespace fs = std::filesystem;
    const auto dir = fs::temp_directory_path() / "starspeed_in_code_saves_test";
    fs::remove_all(dir);
    fs::create_directories(dir);
    std::ofstream(dir / "OLD.SAV", std::ios::binary) << "not a saved game";
    vfs::vfs files;
    games::common::campaign::start from;
    from.build_id = "in_code";
    from.data.program.conversations.clear();
    from.data.program.save_layout = 0;
    from.content = std::make_unique<code_content>();
    auto loaded = games::common::campaign::load_with(files, dir, std::move(from));
    ASSERT_TRUE(loaded) << loaded.error().message;
    auto& game = **loaded;
    EXPECT_FALSE(game.has_original_saves());
    EXPECT_TRUE(game.saved_names().empty()); // (the file is no game of this one)
    EXPECT_FALSE(game.export_original_save(dir / "NEW.SAV"));
    EXPECT_FALSE(fs::exists(dir / "NEW.SAV"));
    EXPECT_FALSE(game.import_original_save(dir / "OLD.SAV"));
}
