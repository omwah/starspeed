#pragma once
/// The pages of controls the scripts have registered (`ss.controls`), as the game finds them by
/// name to open one: the screen `controls.<name>` of the catalogue. Provided by the scripts' loader
/// where the program runs scripts; a game without it has none.

#include "content/content.h"
#include "core/error.h"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::ui {
class screen;
}

namespace starspeed::games::hooks {

/// What a page of controls is read from: the game's files by their paths, and its pictures by name.
struct control_page_sources {
    std::function<std::optional<std::vector<std::uint8_t>>(const std::string&)> files;
    std::function<std::shared_ptr<const content::image>(std::string_view)> pictures;
};

class control_pages {
public:
    /// What the screen of a page is called: this, then the page's name.
    static constexpr std::string_view screen_prefix = "controls.";

    virtual ~control_pages() = default;
    /// The pages registered, by name, in the order they were.
    virtual std::vector<std::string> names() const = 0;
    /// The id of the mod that registered the page `name` (empty: none did).
    virtual std::string mod_of(std::string_view name) const = 0;
    /// The path of the file the page `name` is read from (empty: it has none).
    virtual std::string file_of(std::string_view name) const = 0;
    /// Reads all that describes the page `name` (its file and what its script gives over it), as
    /// opening it does, and runs nothing: what is wrong with it.
    virtual core::result<void> check(std::string_view name,
                                     const control_page_sources& sources) const = 0;
    /// The page `name`, its function run with `numbers` and `texts` in one table. Null where it
    /// cannot be opened (`why` says why: no such page, its script switched off or failed).
    virtual std::unique_ptr<ui::screen> open(std::string_view name,
                                             const std::map<std::string, int, std::less<>>& numbers,
                                             const std::map<std::string, std::string, std::less<>>& texts,
                                             const control_page_sources& sources,
                                             std::string& why) = 0;
};

} // namespace starspeed::games::hooks
