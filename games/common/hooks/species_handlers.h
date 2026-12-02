#pragma once
#include "games/common/hooks/campaign_view.h"
#include "games/common/hooks/ids.h"

#include <entt/entt.hpp>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::games::hooks {

/// The behaviour the game's data picks by name: a module registers it, a species' or a cluster's
/// entry names it. Not settled yet.
class species_handlers {
public:
    /// What a fight won against the species does to the species' records, in the campaign's
    /// cluster; `level` is the fight's.
    using aftermath = std::function<void(campaign_view& view, species_number species, int level)>;
    /// Whether the species' beaten base at `system` keeps its system.
    using spared_base =
        std::function<bool(campaign_view& view, species_number species, entt::entity system)>;

    /// What a cluster does as time passes, on each leg of a journey; `time` is what the leg added.
    using story_event = std::function<void(campaign_view& view, int time)>;

    void add_story_event(std::string name, story_event handler) {
        stories_[std::move(name)] = std::move(handler);
    }
    const story_event* find_story_event(const std::string& name) const {
        return find(stories_, name);
    }
    std::vector<std::string> story_event_names() const { return names(stories_); }

    /// What a species makes of what the ship has done to it, as the species take stock.
    using stock_rule = std::function<void(campaign_view& view, variable_map& vars)>;

    void add_stock_rule(std::string name, stock_rule rule) {
        stocks_[std::move(name)] = std::move(rule);
    }
    const stock_rule* find_stock_rule(const std::string& name) const { return find(stocks_, name); }
    std::vector<std::string> stock_rule_names() const { return names(stocks_); }

    /// What a won fight does to the species' standings, for a game that has a sheet of changes for
    /// them; `level` is the fight's. True when the remains of the species fought last are to be
    /// cleared.
    using fight_sheet = std::function<bool(campaign_view& view, species_number species, int level)>;

    /// Sets the game's sheet (a second one replaces the first).
    void set_fight_sheet(fight_sheet sheet) { sheet_ = std::move(sheet); }
    /// The game's sheet, or null when it has none.
    const fight_sheet* find_fight_sheet() const { return sheet_ ? &sheet_ : nullptr; }

    /// Adds a handler; one of the same name replaces what was there.
    void add_aftermath(std::string name, aftermath handler) {
        aftermaths_[std::move(name)] = std::move(handler);
    }
    void add_spared_base(std::string name, spared_base handler) {
        spared_[std::move(name)] = std::move(handler);
    }

    /// The handler of that name, or null.
    const aftermath* find_aftermath(const std::string& name) const {
        return find(aftermaths_, name);
    }
    const spared_base* find_spared_base(const std::string& name) const {
        return find(spared_, name);
    }

    std::vector<std::string> aftermath_names() const { return names(aftermaths_); }
    std::vector<std::string> spared_base_names() const { return names(spared_); }

private:
    template <class T>
    static const T* find(const std::map<std::string, T>& in, const std::string& name) {
        const auto it = in.find(name);
        return it == in.end() ? nullptr : &it->second;
    }
    template <class T> static std::vector<std::string> names(const std::map<std::string, T>& in) {
        std::vector<std::string> all;
        for (const auto& [name, handler] : in)
            all.push_back(name);
        return all;
    }
    std::map<std::string, aftermath> aftermaths_;
    std::map<std::string, spared_base> spared_;
    std::map<std::string, story_event> stories_;
    std::map<std::string, stock_rule> stocks_;
    fight_sheet sheet_;
};

} // namespace starspeed::games::hooks
