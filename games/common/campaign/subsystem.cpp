#include "games/common/campaign/subsystem.h"

#include <algorithm>
#include <string>

namespace starspeed::games::common {

/// The screens this subsystem owns, from the catalogue's table.
std::vector<std::string_view> campaign_subsystem::screens() const {
    std::vector<std::string_view> owned;
    for (const auto& [screen, owner] : screen_owners())
        if (owner == name())
            owned.push_back(screen);
    return owned;
}

/// The subsystem called `name`, or null.
campaign_subsystem* subsystem_registry::find(std::string_view name) const {
    for (const auto& part : parts_)
        if (part->name() == name)
            return part.get();
    return nullptr;
}

/// The inert record of a subsystem left out.
campaign_subsystem* subsystem_registry::left_out(std::string_view name) const {
    for (const auto& part : left_out_)
        if (part->name() == name)
            return part.get();
    return nullptr;
}

/// Leaves out the subsystems not named.
void subsystem_registry::keep_only(const std::vector<std::string>& names) {
    for (auto it = parts_.begin(); it != parts_.end();) {
        if (std::ranges::find(names, std::string((*it)->name())) == names.end()) {
            left_out_.push_back(std::move(*it));
            it = parts_.erase(it);
        } else {
            ++it;
        }
    }
}

/// The names of those left out.
std::vector<std::string_view> subsystem_registry::left_out_names() const {
    std::vector<std::string_view> names;
    for (const auto& part : left_out_)
        names.push_back(part->name());
    return names;
}

/// The names, in the order registered.
std::vector<std::string_view> subsystem_registry::names() const {
    std::vector<std::string_view> names;
    for (const auto& part : parts_)
        names.push_back(part->name());
    return names;
}

/// Attaches each in order.
void subsystem_registry::attach_all(campaign& host) {
    for (auto& part : parts_)
        part->attach(host);
    for (auto& part : left_out_)
        part->attach(host);
}

/// What is needed and absent, one line for each.
std::vector<std::string> subsystem_registry::unmet_needs() const {
    std::vector<std::string> lines;
    for (const auto& part : parts_)
        for (const auto need : part->needs())
            if (!find(need))
                lines.push_back(std::string(part->name()) + " needs " + std::string(need));
    return lines;
}

/// The catalogue's screens, each with the subsystem that owns it.
const std::vector<std::pair<std::string_view, std::string_view>>& screen_owners() {
    namespace sn = subsystem_names;
    static const std::vector<std::pair<std::string_view, std::string_view>> table = {
        {"intro", sn::campaign_core},
        {"opening", sn::campaign_core},
        {"credits", sn::campaign_core},
        {"main_menu", sn::campaign_core},
        {"alien_menu", sn::fights},
        {"practice_clusters", sn::fights},
        {"view_clusters", sn::ship},
        {"ship_view", sn::ship},
        {"cockpit", sn::fights},
        {"practice_fight", sn::fights},
        {"docking", sn::fights},
        {"chart", sn::chart},
        {"system_page", sn::chart},
        {"system_view", sn::chart},
        {"talk", sn::talks},
        {"trade", sn::trade},
        {"engine_room", sn::ship},
        {"practice_engine_room", sn::ship},
        {"ending", sn::ending},
        {"status_page", sn::ending},
        {"development_title", sn::campaign_core},
    };
    return table;
}

/// The owner of a screen of the catalogue.
std::string_view owner_of_screen(std::string_view screen) {
    for (const auto& [name, owner] : screen_owners())
        if (name == screen)
            return owner;
    return {};
}

} // namespace starspeed::games::common
