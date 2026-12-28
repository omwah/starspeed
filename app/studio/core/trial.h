#pragma once
// A fight tried in the game: played by a person, on a copy of the pack with the changes held, so
// that nothing needs to be saved for it and nothing of it is kept.

#include "studio/core/project.h"

#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>

namespace starspeed::studio {

/// What to fight: an encounter of the pack, or a people in a practice fight.
struct trial_of {
    std::string encounter; ///< its file's name (empty: a practice fight)
    int people = 0;        ///< the people's number
    int size = 1;          ///< the fleet's size, from 1
    /// Files of the copy that are to hold another text than the pack's, by path.
    std::map<std::string, std::string> with;
};

class trials {
public:
    trials();
    /// Ends the game that is still played.
    ~trials();
    trials(const trials&) = delete;
    trials& operator=(const trials&) = delete;

    /// Copies the pack as it is now and starts `game` on the copy, with saved games of its own
    /// and the player's settings. Refused while the game of the last trial is still open.
    core::result<void> start(const project& pack, const std::filesystem::path& game,
                             const trial_of& what);
    /// The same, and waits until the game has ended. If the program is asked to end meanwhile
    /// (Ctrl+C), the game is ended and the copy deleted, and that is the error.
    core::result<void> play(const project& pack, const std::filesystem::path& game,
                            const trial_of& what);
    bool playing() const;
    /// Why the last game ended with an error; told once (none: it did not).
    std::optional<std::string> take_trouble();

private:
    struct one;
    std::unique_ptr<one> last_;
};

} // namespace starspeed::studio
