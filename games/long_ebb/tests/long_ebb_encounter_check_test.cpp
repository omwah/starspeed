// What `starspeed-pack check` says of an encounter whose ships cannot be placed.
#include "pack/pack_tool.h"
#include "temp_root.h"

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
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

TEST(long_ebb_encounter_check, bodies_put_where_they_cannot_be_are_told) {
    namespace fs = std::filesystem;
    const fs::path pack = starspeed::test_files::temp_root() / "starspeed_long_ebb_bodies_check";
    fs::remove_all(pack);
    fs::copy(fs::path(STARSPEED_SOURCE_DIR) / "games/long_ebb", pack, fs::copy_options::recursive);
    fs::create_directories(pack / "bodies");
    std::ofstream(pack / "bodies/margin.json") << R"({"system": "Margin", "bodies": {
        "sys.world": {"place": [0, 100, 0]}, "sys.second": {"place": [0, 30000, 0]}}})";
    std::ofstream(pack / "bodies/again.json") << R"({"system": "margin", "bodies": {}})";
    std::ofstream(pack / "bodies/nowhere.json") << R"({"system": "Nowhere", "bodies": {}})";
    std::ofstream(pack / "encounters/bad.json") << R"({"at": "Harbour",
        "ships": [{"species": "vellid", "kind": "kite", "place": [0, 20000, 0]}],
        "bodies": {"sys.world": {"place": [0, 20000, 0]}}})";
    const auto found = starspeed::tools::pack::check_pack(pack);
    std::string all;
    for (const auto& p : found)
        all += starspeed::tools::pack::format(p) + "\n";
    for (const char* said :
         {"put over where the ship arrives", "the system 'Margin' has no sys.second",
          "already, and the game takes only one", "no system of the pack is called 'Nowhere'",
          "this ship is inside sys.world"})
        EXPECT_NE(all.find(said), std::string::npos) << said << "\n" << all;
}

TEST(long_ebb_encounter_check, a_fleet_its_script_cannot_lead_is_refused) {
    namespace fs = std::filesystem;
    const fs::path pack = starspeed::test_files::temp_root() / "starspeed_long_ebb_fleet_check";
    fs::remove_all(pack);
    fs::copy(fs::path(STARSPEED_SOURCE_DIR) / "games/long_ebb", pack, fs::copy_options::recursive);
    const auto file = pack / "rules/fleet_ships.json";
    std::string text;
    {
        std::ifstream in(file);
        text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    const std::string one = R"({"kind": "hammer", "place": [0, 9000, 0]},)";
    const auto at = text.find(one);
    ASSERT_NE(at, std::string::npos);
    text.insert(at, one);
    const std::string spark = "\"model\": 257";
    ASSERT_NE(text.find(spark), std::string::npos);
    std::ofstream(file) << text.replace(text.find(spark), spark.size(), "\"model\": 300");
    std::string all;
    for (const auto& p : starspeed::tools::pack::check_pack(pack))
        all += starspeed::tools::pack::format(p) + "\n";
    EXPECT_NE(all.find("rules/fleet_ships.json: peoples.orrow.fleets: Fleet 2 has 2 ships of the "
                       "kind hammer"),
              std::string::npos)
        << all;
    EXPECT_NE(
        all.find("rules/fleet_ships.json: peoples.orrow.ships: The model of the ship spark is "
                 "300, and models/fleet.hammers.json has no such model."),
        std::string::npos)
        << all;
}

} // namespace
