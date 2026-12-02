// The Long Ebb's files, judged as the pack tool judges any pack: every file reads, and every file
// is in the provenance ledger with the hash it has.
#include "pack/pack_tool.h"

#include <filesystem>
#include <gtest/gtest.h>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;
using namespace starspeed::tools::pack;

const fs::path game = fs::path(STARSPEED_SOURCE_DIR) / "games/long_ebb";

/// The problems found, one to a line, for a failure's message.
std::string told(const std::vector<problem>& found) {
    std::string out;
    for (const auto& p : found)
        out += format(p) + "\n";
    return out;
}

} // namespace

TEST(long_ebb_pack, passes_the_pack_check) {
    const auto found = check_pack(game);
    EXPECT_TRUE(found.empty()) << told(found);
}

TEST(long_ebb_pack, lists_every_file_in_its_provenance_ledger_with_the_hash_it_has) {
    const auto found = check_provenance(game, game / "ASSETS.toml");
    EXPECT_TRUE(found.empty()) << told(found);
}
