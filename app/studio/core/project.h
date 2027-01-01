#pragma once
// A pack open for changing. A change is first held (staged) in memory and written by `save`;
// every change saved can be undone, after the program has been closed too.
//
// What keeps a person's work safe, whatever asks for a change:
//   - only set files (`scenes/3d/*.json`, `rooms/*.json`), conversations (`dialog/*.json`,
//     `words/*.json`), encounters (`encounters/*.json`), systems' layouts (`bodies/*.json`), data
//     files (`is_data_file` of held_game.h), scripts, and what the trading page has for each item
//     with the files its tool reads that from (trade_page.h), are ever written;
//   - in the pack's other files that have words for the player (word_places.h), as `menus.json` and
//     `layouts/`, nothing but those words is changed, and in a file of a tool's nothing but the
//     words it copies there (word_links.h);
//   - no data file is made but the two of lighting (looks.h), the one of particles (particles.h),
//     the one of sounds (sounds.h) and the one of the star map (star_map.h);
//   - no picture is written but the small ones of suns for the star map (`pictures/suns/*.png`) and
//     the sheets of sprites drawn from models (`sprites/*.png`, with the sprite's own .json);
//   - a data file is changed only if the game, read whole with the change, takes it;
//   - a file, or a part of one, that a tool of the pack's writes (made_files.h) is only read;
//   - an encounter or a layout is written only if the studio wrote it and it is unchanged since;
//   - a set file is changed only if the game's own reader takes it, and only into one it takes;
//   - a script is written only if the studio wrote it and it is unchanged since;
//   - a file changed by something else since it was read is not written over;
//   - nothing is written outside the pack, or through a link.

#include "core/error.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::studio {

/// One file of a change: what it held before and holds after (none: it is not there).
struct file_change {
    std::string path; ///< in the pack, with `/`
    std::optional<std::string> before, after;
};

/// One change: what one command did, and who asked for it.
struct step {
    std::string command, author;
    std::vector<file_change> changes;
};

/// The text of the file at `path`, or none if it is not there; fails if it cannot be read.
core::result<std::optional<std::string>> read_text(const std::filesystem::path& path);

/// Writes `text` to `path` whole or not at all, making the folders it lies in.
core::result<void> write_text(const std::filesystem::path& path, std::string_view text);

/// Where the undo histories are kept when none is named: `STARSPEED_STUDIO_STATE`, else
/// `starspeed-studio` in the user's state folder.
std::filesystem::path default_state_dir();

class project {
public:
    /// Opens the pack in `dir` (a folder with a `game.toml`). Its history is kept in a folder of
    /// its own in `state_dir`, never in the pack.
    static core::result<project> open(const std::filesystem::path& dir,
                                      const std::filesystem::path& state_dir);

    const std::filesystem::path& dir() const { return dir_; }
    /// The folder of the studio's own that its history is in (it may not be there yet).
    const std::filesystem::path& state_dir() const { return state_; }

    /// The file's text with the changes held, or none if there is no such file.
    core::result<std::optional<std::string>> read(const std::string& path) const;

    /// Every file of the pack (and of the changes held), with `/`, sorted.
    std::vector<std::string> files() const;

    /// Refused where the pack spells `path` in other letters, large for small (`content/Looks.json`
    /// for `content/looks.json`): the game takes the two for one file, so a second one would hide
    /// it.
    core::result<void> spelled_so(const std::string& path) const;

    /// Holds a change: each file's `after` is what it is to hold, its `before` is filled in here.
    /// Refused as said above; then nothing of the change is held. `made_from` gives, for files of
    /// it, the text the change was made from (none: there was no such file): where a file holds
    /// another by now, it is refused.
    using texts_before = std::map<std::string, std::optional<std::string>>;
    core::result<void> stage(step change, const texts_before& made_from = {});

    bool unsaved() const { return !staged_.empty(); }

    /// Writes the changes held, and returns the files written.
    core::result<std::vector<std::string>> save();

    /// Drops the changes held.
    void discard();

    /// Takes back the last change: a held one, else the last one saved (which writes the files).
    core::result<step> undo();
    /// Makes the last change taken back again.
    core::result<step> redo();

    /// The changes saved and not taken back, oldest first (their files' texts left out).
    core::result<std::vector<step>> history() const;
    /// What the file at `path` held before and after each change not taken back, the latest first
    /// (none where the history cannot be read).
    std::vector<std::string> earlier_texts(const std::string& path) const;

    /// What a copy of the pack is for. One only to be read has its files linked to the pack's own
    /// where the system can, which takes no time and no room: nothing may be written into them.
    enum class copied : std::uint8_t { to_be_used, to_be_read };
    /// Writes the pack as it is with the changes held into `to`, which must not be there.
    core::result<void> copy_to(const std::filesystem::path& to,
                               copied as = copied::to_be_used) const;

private:
    std::filesystem::path dir_, state_;
    std::vector<step> staged_, taken_back_;
    /// The saved changes undone since the last held one was taken back: `redo` makes these first.
    std::size_t saved_undone_ = 0;

    core::result<std::filesystem::path> place_of(const std::string& path) const;
};

} // namespace starspeed::studio
