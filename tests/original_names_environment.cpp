// Tests that run no modules name the places among the world's variables as the original games do:
// the program does it as a game's module loads.
#include "games/originals/originals.h"

#include <gtest/gtest.h>

namespace {

/// Gives the places their original names before the tests run.
class original_names final : public ::testing::Environment {
public:
    void SetUp() override { starspeed::games::originals::install_world_fields(); }
};

const auto* const installed = ::testing::AddGlobalTestEnvironment(new original_names);

} // namespace
