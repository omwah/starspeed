#pragma once
// The words of a pack that the player reads, all in one list: each with where the game shows it,
// whether it fits there, the places that have it a second time and the days it says.

#include "studio/core/held_game.h"
#include "studio/core/made_files.h"
#include "studio/core/word_links.h"

#include <optional>
#include <string>
#include <vector>

namespace starspeed::studio {

/// A place that has the words.
struct word_member {
    word_at place;
    std::string words, shows;
    bool known = false;  ///< the studio knows where the game shows this place
    std::string made_by; ///< the tool that writes it (empty: none does)
};

/// How much of the words fits where they are shown.
struct word_fit {
    bool fits = true;
    int letters = 0; ///< about how many letters there is room for
    int lines = 1;   ///< the lines there are
};

/// A day the words say, as in "until day 16".
struct said_day {
    int day = 0;
    std::string system;         ///< the star system it is said of (empty: none is named)
    std::string field;          ///< the system's own value that is a day (empty: it has none)
    int now = 0;                ///< what that is
    std::optional<bool> agrees; ///< whether the system has the day said (none: it has no day)
};

struct game_word {
    /// The places that have these words, the one to change them at first.
    std::vector<word_member> at;
    std::string shows; ///< where the game shows them, a sentence
    std::string words;
    std::optional<word_fit> fit; ///< none: the studio does not know the room there
    std::optional<int> captions; ///< what is said in a talk: how many captions it makes
    std::vector<said_day> days;
    std::string why_not;       ///< why `words.set` cannot change them (empty: it can)
    std::vector<word_at> also; ///< other words that say the same, and are changed by themselves
    /// Whether all the places say the same.
    bool alike() const;
    /// Whether the words, where they are shown or one of their places have `small`, which is in
    /// small letters.
    bool matches(const std::string& small) const;
};

/// Every word of the pack, file by file.
core::result<std::vector<game_word>> words_of(const project& pack, const held_game& game);

/// The one of `all` that has a place, given as `file#place` (a list's things by number, id or
/// name); null where none has it.
const game_word* word_called(const std::vector<game_word>& all, const project& pack,
                             const std::string& place);

/// Whether the words fit where they are shown, as a sentence.
std::string room_words(const game_word& one);

/// `place` as the commands take and give it: `file#place`.
std::string told_place(const word_at& place);

/// Why the game could not show `now` in the place of `was` (nothing: it can): the letters must be
/// those its fonts have, and what the game fills in, as `%d` or `{pilot}`, must stay.
std::optional<std::string> words_fault(const std::string& was, const std::string& now,
                                       bool in_talk);

/// Why the game could not show `words` as a name (nothing: it can): the letters must be those its
/// fonts have, without the signs it fills something in at. `example` is what the answer gives.
std::optional<std::string> letters_fault(const std::string& words, const std::string& example);

/// Why the menus or the opening or closing pages `file` would show words of the text `now` past the
/// edge of their page or line, where those of `was` are other words: starspeed-pack check fails on
/// such words. Nothing where they fit.
std::optional<std::string> no_room_on_page(const held_game& game, const std::string& file,
                                           const std::string& was, const std::string& now);

/// What the words say of days that the star systems do not have (any more), a sentence each.
std::vector<std::string> days_wrong(const std::vector<game_word>& all, const std::string& system);

} // namespace starspeed::studio
