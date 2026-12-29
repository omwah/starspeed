#pragma once
// A part of the saved game that a module keeps. A C++ module registers a named section with the
// `save_sections` service; the campaign writes each section under its name in the saved game (with
// the section's version) and gives it back what it wrote when the game is loaded. Not settled yet.
#include "core/words.h"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::hooks {

/// What happens when a saved game has no section of a registered name (an older game, or one made
/// without the module).
enum class section_missing {
    defaults, ///< the section is reset, as for a new game, and the load goes on
    refuse    ///< the load is refused, naming the section
};

/// One section of the saved game.
class save_section {
public:
    /// The longest name, the highest version and the biggest a section may be when written.
    static constexpr std::size_t longest_name = 48;
    static constexpr int highest_version = 1000;
    static constexpr std::size_t largest_text = 1u << 20;

    virtual ~save_section() = default;
    /// Its name: 1 to 48 of `a-z`, `0-9`, `_` and `.`, unique among the sections.
    virtual std::string_view name() const = 0;
    /// The version it writes (1 to 1000). A saved game written by a later version is refused;
    /// `read` is told the version of an earlier one so that it can read the older form.
    virtual int version() const = 0;
    /// What is done when a saved game lacks the section (default: it is reset).
    virtual section_missing when_missing() const { return section_missing::defaults; }
    /// What the section keeps now, as JSON.
    virtual nlohmann::json write() const = 0;
    /// Takes what a saved game of `version` held. Returns nothing if it was read; otherwise why
    /// not, and the load is refused naming the section and the words.
    virtual std::string read(const nlohmann::json& data, int version) = 0;
    /// Puts the section as it is in a new game (also used for a missing section that defaults).
    virtual void reset() = 0;
};

/// A section as it was registered: its name, version and rule as they were then (a section that
/// answers differently later is not believed), and the section itself.
struct registered_section {
    std::string name;
    int version = 1;
    section_missing missing = section_missing::defaults;
    std::shared_ptr<save_section> section;
};

/// The sections the modules have registered.
class save_sections {
public:
    static constexpr std::size_t most = 16;
    virtual ~save_sections() = default;
    /// Registers a section. Returns nothing if it was added; otherwise why not (a name that is not
    /// plain or taken, a version out of range, more than `most` sections). The answer must be
    /// looked at.
    [[nodiscard]] virtual std::string add(std::shared_ptr<save_section> section) = 0;
    /// The sections, in the order they were registered.
    virtual const std::vector<registered_section>& all() const = 0;
};

/// The sections as the program keeps them.
class save_section_list final : public save_sections {
public:
    [[nodiscard]] std::string add(std::shared_ptr<save_section> section) override {
        if (!section)
            return core::tr("save_sections.there_no_section");
        const auto name = std::string(section->name());
        if (name.empty() || name.size() > save_section::longest_name ||
            !std::ranges::all_of(name, [](char c) {
                return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.';
            }))
            return core::tr("save_sections.sections_name_not_1_48", {name});
        if (section->version() < 1 || section->version() > save_section::highest_version)
            return core::tr("save_sections.section_has_version_outside_1", {name});
        if (std::ranges::any_of(sections_, [&](const auto& s) { return s.name == name; }))
            return core::tr("save_sections.section_registered_already", {name});
        if (sections_.size() >= most)
            return core::tr("save_sections.there_already_sections", {std::to_string(most)});
        const auto version = section->version();
        const auto missing = section->when_missing();
        sections_.push_back({name, version, missing, std::move(section)});
        return {};
    }
    const std::vector<registered_section>& all() const override { return sections_; }

private:
    std::vector<registered_section> sections_;
};

} // namespace starspeed::games::hooks
