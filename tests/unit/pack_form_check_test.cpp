// What `starspeed-pack check` says of the looks of a pack's forms (layouts/controls/ and
// layouts/control_skins/, which the scripts' pages of the kind "form" name): each made by changing
// one file of the example pack small-trade, whose order book is such a page.
#include "pack/pack_tool.h"
#include "temp_root.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

namespace {

namespace fs = std::filesystem;
using namespace starspeed::tools::pack;

fs::path copy_of(const std::string& name) {
    const fs::path to = starspeed::test_files::temp_root() / ("form_check_" + name);
    fs::remove_all(to);
    fs::copy(fs::path(STARSPEED_SOURCE_DIR) / "packs/examples/small-trade", to,
             fs::copy_options::recursive);
    return to;
}

void change(const fs::path& file, const std::string& from, const std::string& to) {
    std::ifstream in(file, std::ios::binary);
    std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    in.close();
    const auto at = text.find(from);
    ASSERT_NE(at, std::string::npos) << from;
    text.replace(at, from.size(), to);
    std::ofstream(file, std::ios::binary) << text;
}

std::string all_of(const std::vector<problem>& found) {
    std::string out;
    for (const auto& p : found)
        out += format(p) + "\n";
    return out;
}

const problem* told(const std::vector<problem>& found, std::string_view what) {
    const auto p = std::ranges::find_if(
        found, [&](const problem& p) { return format(p).find(what) != std::string::npos; });
    return p == found.end() ? nullptr : &*p;
}

} // namespace

TEST(pack_form_check, a_look_that_cannot_be_read_is_an_error_naming_the_file) {
    const auto pack = copy_of("unread");
    const auto look = pack / "layouts/controls/order_book.json";
    change(look, R"("skin")", R"("scheme": "mauve", "skin")");
    auto found = check_pack(pack);
    const auto* p = told(found, "there is no colour scheme called 'mauve'");
    ASSERT_NE(p, nullptr) << all_of(found);
    EXPECT_FALSE(p->warning);
    EXPECT_EQ(p->file, "layouts/controls/order_book.json");
    change(look, R"("scheme": "mauve")", R"("controls": [])");
    found = check_pack(pack);
    EXPECT_NE(told(found, "'controls'"), nullptr) << all_of(found);
}

TEST(pack_form_check, a_look_nothing_names_is_a_warning) {
    const auto pack = copy_of("files");
    fs::copy_file(pack / "layouts/controls/order_book.json",
                  pack / "layouts/controls/spare_book.json");
    fs::copy_file(pack / "layouts/control_skins/pictures.json",
                  pack / "layouts/control_skins/spare.json");
    const auto found = check_pack(pack);
    const auto* p = told(found, "no script names this look");
    ASSERT_NE(p, nullptr) << all_of(found);
    EXPECT_TRUE(p->warning);
    EXPECT_EQ(p->file, "layouts/controls/spare_book.json");
    p = told(found, "no page has this look");
    ASSERT_NE(p, nullptr) << all_of(found);
    EXPECT_TRUE(p->warning);
    EXPECT_EQ(p->file, "layouts/control_skins/spare.json");
}

TEST(pack_form_check, a_form_in_a_pack_of_an_older_format_is_an_error) {
    const auto pack = copy_of("format");
    change(pack / "game.toml", "format = 11", "format = 6");
    const auto found = check_pack(pack);
    EXPECT_NE(told(found, "pack format 7 brought: say format = 7"), nullptr) << all_of(found);
}

TEST(pack_form_check, a_skin_only_a_script_names_is_read_and_so_is_one_nothing_names) {
    const auto pack = copy_of("skin");
    std::ofstream(pack / "layouts/control_skins/scripted.json") << R"({"row": 3})";
    std::ofstream(pack / "layouts/control_skins/unused.json") << R"({"pad": 99})";
    std::ofstream(pack / "scripts/wheel.lua", std::ios::app) << "\n-- skin = 'scripted'\n";
    const auto found = check_pack(pack);
    for (const std::string name : {"scripted", "unused"}) {
        const auto* p = told(found, "layouts/control_skins/" + name + ".json: '");
        ASSERT_NE(p, nullptr) << name << "\n" << all_of(found);
        EXPECT_FALSE(p->warning);
    }
}
