#pragma once
// A pack's front end, as its files describe it: a title sequence, the menus, and from them a new
// game, a saved one, the settings and the way out.

#include "core/error.h"
#include "games/common/hooks/front_end.h"
#include "games/common/hooks/menu_lines.h"
#include "games/common/hooks/port_pages.h"
#include "games/common/hooks/screen_catalog.h"
#include "games/common/sequence/menus.h"
#include "games/common/sequence/sequence.h"
#include "games/common/sequence/sequence_screen.h"
#include "vfs/vfs.h"

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::pack {

/// The file of a pack's menus, and the sequence played as its game starts
/// (`sequences/title.json`).
inline constexpr std::string_view menus_file = "menus.json";
inline constexpr std::string_view title_sequence = "title";

/// What a pack's front end is made of: its menus (none: the game starts at once), and the
/// sequences they and the title name, by name.
struct front_files {
    std::optional<sequence::menus> menus;
    std::map<std::string, sequence::sequence, std::less<>> sequences;

    bool has_title() const { return sequences.contains(title_sequence); }
};

/// The path of a sequence's file.
std::string sequence_file(std::string_view name);

/// Reads a pack's menus and sequences from `files`. A picture they name must be one `pictures`
/// has; a screen a line opens one of `screens` (the names the game's catalogue makes) that may be
/// opened from a menu; and a line may open the settings only if they are `settings_drawn`. What is
/// wrong is told naming the file, and the page and line.
core::result<front_files> read_front_files(const vfs::vfs& files,
                                           const sequence::picture_source& pictures,
                                           const std::vector<std::string>& screens,
                                           bool settings_drawn);

/// The parts of a pack's front end, which share what they read: the front end itself; the title
/// a game goes back to (the first page of the menus); the catalogue of screens, without those the
/// pack's content cannot make; and the lines under the menus (only those mods add, on the pack's
/// own pages).
struct front_parts {
    std::unique_ptr<hooks::front_end> front;
    std::function<std::unique_ptr<hooks::port_pages>(std::unique_ptr<hooks::port_pages>)> pages;
    std::function<std::unique_ptr<hooks::screen_catalog>(std::unique_ptr<hooks::screen_catalog>)>
        catalog;
    std::function<std::unique_ptr<hooks::menu_lines>(std::unique_ptr<hooks::menu_lines>)> lines;
};

/// Makes the parts of a pack's front end. They learn the run they serve when the front end or the
/// catalogue is first asked something by it (the catalogue's list of names, asked with no run,
/// withholds nothing until then).
front_parts make_front_parts();

} // namespace starspeed::games::pack
