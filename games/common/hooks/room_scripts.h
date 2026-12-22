#pragma once
/// The rooms the scripts have registered (`ss.room`), as the game finds them by name to enter one:
/// a playing is the room's script, ready to run on the room's screen. Provided by the scripts'
/// loader where the program runs scripts; a game without it has no rooms.


#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::room {
struct room_options;
class room_script;
} // namespace starspeed::games::room

namespace starspeed::games::hooks {

/// (What a room is and how it is played are the wide side's: room/room_script.h.)

class room_scripts {
public:
    virtual ~room_scripts() = default;
    /// The rooms registered, by name, in the order they were.
    virtual std::vector<std::string> names() const = 0;
    /// How the room `name` is played, as its script registered it (none: no such room).
    virtual std::optional<room::room_options> options(std::string_view name) const = 0;
    /// The id of the mod that registered the room `name` (empty: none did).
    virtual std::string mod_of(std::string_view name) const = 0;
    /// A playing of the room `name`, given `arguments` (a table as JSON; empty: an empty one).
    /// Null where there is none (`why` says why: no such room, its script switched off).
    virtual std::shared_ptr<room::room_script>
    play(std::string_view name, const std::string& arguments, std::string& why) = 0;
};

} // namespace starspeed::games::hooks
