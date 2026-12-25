// What `starspeed-pack check` says of a pack's pages of controls (layouts/controls/, the looks of
// layouts/control_skins/, and the scripts' `ss.controls`): each made by changing one file of the
// example pack small-trade, whose order book is such a page.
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
    const fs::path to = starspeed::test_files::temp_root() / ("controls_check_" + name);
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

TEST(pack_controls_check, a_page_that_cannot_be_read_is_an_error_naming_the_place) {
    const auto pack = copy_of("unread");
    change(pack / "layouts/controls/order_book.json", R"("kind": "slider")", R"("kind": "slidr")");
    auto found = check_pack(pack);
    const auto* p = told(found, "layouts/controls/order_book.json");
    ASSERT_NE(p, nullptr) << all_of(found);
    EXPECT_FALSE(p->warning);
    EXPECT_NE(told(found, "controls[3].controls[1]: a control needs a 'kind', which is one of"),
              nullptr)
        << all_of(found);
    change(pack / "layouts/controls/order_book.json", R"("kind": "slidr")", R"("kind": "slider")");
    change(pack / "layouts/controls/order_book.json", R"("skin")", R"("scheme": "mauve", "skin")");
    found = check_pack(pack);
    EXPECT_NE(told(found, "there is no colour scheme called 'mauve'"), nullptr) << all_of(found);
}

TEST(pack_controls_check, a_page_with_no_file_and_a_file_with_no_page_are_told) {
    const auto pack = copy_of("files");
    fs::rename(pack / "layouts/controls/order_book.json", pack / "layouts/controls/ledger.json");
    fs::copy_file(pack / "layouts/control_skins/pictures.json",
                  pack / "layouts/control_skins/spare.json");
    const auto found = check_pack(pack);
    const auto* p = told(found, "has no file layouts/controls/order_book.json");
    ASSERT_NE(p, nullptr) << all_of(found);
    EXPECT_FALSE(p->warning);
    p = told(found, "no script registers a page of controls with this file");
    ASSERT_NE(p, nullptr) << all_of(found);
    EXPECT_TRUE(p->warning);
    p = told(found, "no page of controls has this look");
    ASSERT_NE(p, nullptr) << all_of(found);
    EXPECT_TRUE(p->warning);
    EXPECT_EQ(p->file, "layouts/control_skins/spare.json");
}

TEST(pack_controls_check, a_page_opened_that_none_registers_and_an_old_format_are_errors) {
    const auto pack = copy_of("opened");
    change(pack / "game.toml", "format = 7", "format = 6");
    change(pack / "scripts/order_book.lua", "ss.register_action(",
           "ss.on('chart_closed', function() ss.screen.open('controls.stores') end)\n"
           "ss.register_action(");
    const auto found = check_pack(pack);
    EXPECT_NE(told(found, "opens a page of controls no script registers; those registered are: "
                          "order_book"),
              nullptr)
        << all_of(found);
    EXPECT_NE(told(found, "pack format 7 brought: say format = 7"), nullptr) << all_of(found);
}
