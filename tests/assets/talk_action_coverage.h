#pragma once
// Every action the shipped conversation graphs of a game ask for is one the rules know.
#include "games/common/campaign/campaign.h"
#include "games/common/campaign/campaign_view_adapter.h"
#include "games/common/campaign/default_rules.h"
#include "games/common/hooks/talk_actions.h"
#include "games/common/world/components.h"
#include "games/originals/originals.h"

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <memory>
#include <nlohmann/json.hpp>
#include <set>
#include <string>

namespace starspeed::testing {

inline void gather_actions(const nlohmann::json& node, std::set<std::string>& into) {
    if (node.is_object())
        if (const auto it = node.find("actions"); it != node.end() && it->is_array())
            for (const auto& action : *it)
                if (action.is_string())
                    into.insert(action.get<std::string>());
    if (node.is_structured())
        for (const auto& child : node)
            gather_actions(child, into);
}

/// Asks the rules (the first game's unless others are given) each action of the graphs in
/// `games/<game>/dialog` of a campaign that has a game begun.
inline void expect_every_action_known(
    games::common::campaign& game, const std::string& dir,
    std::shared_ptr<ext::registry> rules = games::originals::default_rules()) {
    std::set<std::string> actions;
    const auto graphs = std::filesystem::path(STARSPEED_SOURCE_DIR) / "games" / dir / "dialog";
    for (const auto& entry : std::filesystem::directory_iterator(graphs)) {
        if (entry.path().extension() != ".json")
            continue;
        std::ifstream in(entry.path());
        gather_actions(nlohmann::json::parse(in), actions);
    }
    ASSERT_GT(actions.size(), 10u) << graphs;
    const ext::service_ref<games::hooks::talk_actions> service(*rules);
    games::common::campaign_view_adapter view(game);
    auto& vars = view.vars();
    for (const auto& action : actions) {
        const auto colon = action.find(':');
        const games::hooks::talk_call call{2, action.substr(0, colon),
                                           colon == std::string::npos ? std::string()
                                                                      : action.substr(colon + 1),
                                           &vars, [](bool) {}};
        EXPECT_TRUE(service->run(view, call).handled) << dir << ": " << action;
    }
}

} // namespace starspeed::testing
