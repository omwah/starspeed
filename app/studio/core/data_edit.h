#pragma once
// A change of single values in a pack's data files, as the commands of systems, prices, peoples,
// journeys and data make it: the rest of each file stays as it is, the game's own readers judge
// the whole before it is held, and the answer tells each value as it was and as it is.

#include "studio/core/command_table.h"
#include "studio/core/held_game.h"
#include "studio/core/word_links.h"

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace starspeed::studio {

class data_edit {
public:
    explicit data_edit(studio_session& on) : on_(on) {}

    /// The text of the pack's file with the changes made so far; an error where it has none. The
    /// file is read once: a change something else makes to it later refuses the edit.
    core::result<std::string> text(const std::string& file) const;
    /// Takes `text` as what the file held when the command read it.
    void made_from(const std::string& file, std::string text) { read_[file] = std::move(text); }
    /// Has the change make the file, which the pack has not, starting from `text`. Where something
    /// else has made it by the end, the edit is refused.
    void make(const std::string& file, std::string text);
    /// The value at a place, or null where there is none.
    nlohmann::ordered_json value(const std::string& file, const std::string& at) const;

    /// Sets the value at `at`, making the objects it lies in where they are not there.
    core::result<void> set(const std::string& file, const std::string& at,
                           const nlohmann::ordered_json& value);
    /// Adds `value` after the last one of the list at `list`.
    core::result<void> append(const std::string& file, const std::string& list,
                              const nlohmann::ordered_json& value);
    /// The same for an object, laid out as the last one of the list is.
    core::result<void> append_alike(const std::string& file, const std::string& list,
                                    const nlohmann::ordered_json& value);
    /// Puts `values` in place of the `count` elements from `first` on of the list at `list`.
    core::result<void> replace(const std::string& file, const std::string& list, std::size_t first,
                               std::size_t count,
                               const std::vector<nlohmann::ordered_json>& values);
    /// Takes away what is at `at`, and with `emptied` the objects that hold nothing more by it.
    core::result<void> remove(const std::string& file, const std::string& at, bool emptied = false);

    /// Puts `text` in place of what the file holds, where it is no JSON: the answer tells that
    /// `now` is at the place `at`, where `was` was.
    void put(const std::string& file, std::string text, const std::string& at,
             nlohmann::ordered_json was, nlohmann::ordered_json now);

    /// Has the value at `at` be spelled as the file had it before one of the changes in the pack's
    /// history, where that comes to the same: `same` makes of a value what it comes to.
    void spell_as_before(const std::string& file, const std::string& at,
                         const std::function<nlohmann::json(const nlohmann::json&)>& same);

    /// Whether the change makes another text of one of the file's that was `words` (the start of
    /// it, where it is long: `shortened`).
    bool changed_text(const std::string& file, const std::string& words) const;

    /// Adds a sentence to the answer (once).
    void say(const std::string& sentence);

    /// What is still to say, once the game as changed is known.
    using told = std::function<void(data_edit&, const held_game& after)>;
    /// Has the changes judged and holds them as one step of `command`; with `preview` in `args`
    /// they are told and not held. A change that would keep saved games from loading is refused
    /// until `args` say `breaks_saves`.
    core::result<nlohmann::ordered_json> finish(const std::string& command,
                                                const nlohmann::ordered_json& args,
                                                const held_game& before, const told& more = {});

private:
    struct change {
        std::string file, at;
        nlohmann::ordered_json was, now;
    };
    studio_session& on_;
    mutable std::map<std::string, std::string> read_; ///< the files, as they were first read
    std::map<std::string, std::string> texts_;        ///< the files changed, as they are to be
    std::vector<change> changes_;
    std::vector<std::string> says_;
    std::vector<word_link> links_;

    void note(const std::string& file, const std::string& at, nlohmann::ordered_json was,
              nlohmann::ordered_json now);
    void say_who_gets_it(const held_game& before);
    /// Makes a change of words at the other places that have the same words (word_links.h), and
    /// keeps the links as they were before it.
    core::result<void> carry_words(const std::vector<maker>& makers);
    /// What the file held before the change, but for the words that a tool copies there from words
    /// the change has made the same.
    std::string but_for_copies(const std::string& file, const std::string& was) const;
    /// The tools that read what the change changes, but for those whose files have the change
    /// already.
    std::vector<std::string> tools_to_run(const std::vector<maker>& makers) const;
    /// The text at a place as the change leaves it.
    std::optional<std::string> now_at(const word_at& place) const;
    /// Brings the checksums that the pack's ledgers have of the changed files up to date.
    core::result<void> bring_ledgers_up_to_date();
};

/// What would keep saved games from loading, where `message` is the refusal of a change because of
/// that, which `breaks_saves` lets through (none: it is another refusal).
std::optional<std::string> saves_lost_by(const std::string& message);

/// The arguments every command that changes data takes besides its own.
std::vector<argument> with_data_arguments(std::vector<argument> takes);

/// What a person calls a people: its name in the game's words, else in its files.
std::string people_words(const held_game& game, int number);

/// The names, with commas between.
std::string listed(const std::vector<std::string>& names);

/// Whether `value` is a whole number from `least` to `most` (one too large for the program is not).
bool whole_from(const nlohmann::ordered_json& value, long long least, long long most);

/// Says in the answer `out`, which tells values of `file`, that they are the program's where they
/// are.
void tell_source(nlohmann::ordered_json& out, const held_game& game, const std::string& file);

std::string in_small_letters(std::string_view text);

} // namespace starspeed::studio
