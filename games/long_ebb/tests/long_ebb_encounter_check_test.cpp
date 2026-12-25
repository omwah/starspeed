// What `starspeed-pack check` says of an encounter whose ships cannot be placed.
#include "pack/pack_tool.h"
#include "temp_root.h"

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <string>

namespace {

TEST(long_ebb_encounter_check, ships_that_cannot_be_are_refused) {
    namespace fs = std::filesystem;
    const fs::path pack = starspeed::test_files::temp_root() / "starspeed_long_ebb_placed_check";
    fs::remove_all(pack);
    fs::copy(fs::path(STARSPEED_SOURCE_DIR) / "games/long_ebb", pack,
             fs::copy_options::recursive);
    std::ofstream(pack / "encounters/bad.json") << R"({"at": "Margin", "ships": [
        {"species": "orrow", "kind": "hammer", "place": [0, 18000, 0]},
        {"species": "orrow", "kind": "hammer", "place": [0, 25000, 0]},
        {"species": "orrow", "kind": "spark", "place": [0, 18100, 0]},
        {"species": "vellid", "kind": "skiff", "place": [9000, 9000, 0]},
        {"species": "vellid", "kind": "kite", "place": [0, 500, 0]},
        {"species": "sesh", "kind": "skiff", "place": [0, 90000, 0]},
        {"species": "warden", "kind": "kite", "place": [20000, 0, 0]}]})";
    std::ofstream(pack / "encounters/worse.json") << R"({"at": "Margin", "ships": [
        {"species": "nobody", "kind": "kite", "place": [30000, 0, 0]}]})";
    const auto found = starspeed::tools::pack::check_pack(pack);
    std::string all;
    for (const auto& p : found)
        all += starspeed::tools::pack::format(p) + "\n";
    for (const char* said :
         {"can lead only 1 of the kind 'hammer'", "this ship overlaps ship 1",
          "has no kind of ship called 'skiff'. Its kinds are: kite.", "overlaps your ship",
          "more than 60000 units", "'warden' places no ships", "no species called 'nobody'"})
        EXPECT_NE(all.find(said), std::string::npos) << said << "\n" << all;
    EXPECT_EQ(all.find("last_copies"), std::string::npos) << all;
}

} // namespace
