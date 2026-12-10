#pragma once
// A game's catalogue of screens without those its content cannot make.

#include "games/common/hooks/screen_catalog.h"
#include "games/common/supply/content_source.h"

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::pack {

/// Whether `content` holds what the cockpit, and the pages drawn in it (the program's menus, Pause,
/// Settings and the file dialog), are drawn from: its picture and the ship models.
bool content_draws_cockpit(const supply::content_source& content);

/// Whether `content` can draw the pages of the cockpit's window (Pause, Settings, the file dialog
/// and mods' pages): it has the cockpit, or a layout of those pages that is not over the cockpit.
bool content_draws_window_pages(const supply::content_source& content);

/// What `content` lacks of what the catalogue's screen `name` is made from: empty when the screen
/// can be made, else one sentence that names what is missing by its file in a pack. A name it does
/// not know lacks nothing.
std::string content_lacks(const supply::content_source& content, std::string_view name);

/// Whether `content` holds what the catalogue's screen `name` is made from (see the table of what a
/// game's content gives the screens). A name it does not know is taken to be there.
bool content_makes(const supply::content_source& content, std::string_view name);

/// The names `content_makes` has a rule for.
std::vector<std::string_view> screens_with_rules();

/// Whether a line of a front-end menu may open the catalogue's screen `name`: one that needs no
/// game being played, and no system or species to be named (a menu's line gives none).
bool opens_from_a_menu(std::string_view name);

/// Where a catalogue finds the content of the game it serves (null: none is loaded yet, and
/// nothing is withheld). It is given the run the catalogue is asked in, when there is one.
using content_finder = std::function<const supply::content_source*(hooks::host_view*)>;

/// Whether the game has the screen's subsystem (given the screen's name): false for a screen of a
/// subsystem the game leaves out. Without one, every screen's subsystem is there.
using subsystem_filter = std::function<bool(std::string_view)>;

/// `next`, without the names whose content the game lacks or whose subsystem it leaves out: they
/// are not listed, and a screen of one is not made (nothing of it is asked for).
std::unique_ptr<hooks::screen_catalog> withhold_screens(std::unique_ptr<hooks::screen_catalog> next,
                                                        content_finder content,
                                                        subsystem_filter has_subsystem = {});

} // namespace starspeed::games::pack
