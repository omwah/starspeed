#pragma once
// A pack's conversations: the graph (dialog/<name>.json) and the words (words/<name>.json) that
// one entry of the conversation index names. Every change is made to the two files' own text, so
// that the rest of them stays as it was, and is taken only if the game's own readers take both.

#include "core/error.h"
#include "studio/core/project.h"

#include <cstddef>
#include <filesystem>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::studio::talk {

using json = nlohmann::ordered_json;

/// One conversation of the index.
struct entry {
    std::string name; ///< the graph's name, as the index gives it
    int species = 0;
    std::string of; ///< the name it belongs to, where it is no species'
    int cluster = 1;
    std::string graph_file, words_file;
};

/// Whether `path` is a file of a conversation: `dialog/<name>.json` or `words/<name>.json`.
bool is_talk_file(std::string_view path);

/// A moment of a conversation to draw, as the game shows it.
struct picture_request {
    entry at;
    std::string state;                  ///< empty: as the conversation opens
    json values = json::object();       ///< variables set by hand
    int caption = -1;                   ///< which caption, from 0 (-1: the last, with the replies)
};

/// Why the game would not read `text` as the conversation file `path`; nothing if it would.
std::optional<std::string> unreadable(const std::string& path, std::string_view text);

/// The conversations the pack's index lists (none where the pack has no index).
core::result<std::vector<entry>> list(const project& pack);

/// A conversation as it is, the changes held included.
struct conversation {
    entry at;
    std::string graph_text, words_text;
    json graph, words;
    int most_lines = 6, most_buttons = 2; ///< what the pack's talk layout has places for
    int caption_width = 0;                ///< where the layout shows captions, their width
    int talk_font = 0;                    ///< and the speaker's lettering among the talk fonts
    std::string speaker;
};

/// The conversation named `name`.
core::result<conversation> load(const project& pack, const std::string& name);

/// The conversation for the window and for agents: speaker, start rules, states with what each
/// says and offers, the pool of replies, where the boxes are drawn.
json describe(const conversation& talk);

/// What may be wrong: states never reached, dead ends, answers that do nothing, words that make
/// many captions, replies never used. Each with its `state` (empty: of the whole conversation).
json warnings(const project& pack, const conversation& talk);

/// The words of a node as the captions break them, two lines to a caption (empty where the pack
/// has no captions or its lettering cannot be read).
std::vector<std::string> captions_of(const project& pack, const conversation& talk,
                                     const std::string& words);

/// The variables the conversation tests or changes, sorted.
std::vector<std::string> variables_of(const conversation& talk);

/// How to play a conversation by hand.
struct played_from {
    std::string state;      ///< empty: as the conversation opens
    json values;            ///< variables set by hand: name to number or text
    std::vector<int> picks; ///< the offers taken, in order (the offers' `pick` numbers)
};

/// Plays the conversation with the game's own walker: what each state says and offers, which
/// answers are left out and why, what would be done. Nothing of the pack is changed.
core::result<json> play(const conversation& talk, const played_from& how);

/// The two files' new texts.
struct edited {
    std::string graph, words;
    json note = json::object(); ///< what else to tell of the change
};

// ---- the changes -------------------------------------------------------------------------------
// Each is refused with a sentence that says what is wrong.

/// What the state says. `everywhere` states that share the node change with it.
core::result<edited> set_words(const conversation& talk, const std::string& state,
                               const std::string& text);
/// The words file `words` with `text` as what the node `node` says, broken into lines as it was.
core::result<std::string> with_said(const std::string& words, std::size_t node,
                                    const std::string& text);
/// The words file `words` with `text` as its reply `label`, where the nodes name it too.
core::result<std::string> with_reply(const std::string& words, std::size_t label,
                                     const std::string& text);
/// Changes the answer `answer` of the state: keys `text`, `from` (a script gives the answers that
/// stand here), `target`, `actions`, `effects`, `when` (a null takes one away).
core::result<edited> set_answer(const conversation& talk, const std::string& state,
                                std::size_t answer, const json& values);
/// Adds an answer: a `line` of the list (left) or a `button` (right).
core::result<edited> add_answer(const conversation& talk, const std::string& state,
                                const std::string& kind, const json& values);
core::result<edited> remove_answer(const conversation& talk, const std::string& state,
                                   std::size_t answer);
/// A new state that says `text`; read, it goes on to `then`.
core::result<edited> add_state(const conversation& talk, const std::string& state,
                               const std::string& text, const std::string& then);
core::result<edited> remove_state(const conversation& talk, const std::string& state);
core::result<edited> rename_state(const conversation& talk, const std::string& state,
                                  const std::string& to);
/// Keys `remember`, `continue`, `goes_on`, `speaker`, `on_enter`, `actions`, `end`, `node`,
/// `switch`, `entry`.
core::result<edited> set_state(const conversation& talk, const std::string& state,
                               const json& values);
core::result<edited> set_start(const conversation& talk, const json& rules);
/// Keys `inserts` and `speakers`, each as the graph has it: what "{name}" stands for, and the names
/// of those who speak for a state (a null takes one away).
core::result<edited> set_names(const conversation& talk, const json& values);
/// Where the boxes of the graph are drawn: `{"state": [x, y], ...}`, kept in the graph file under
/// `_studio`, which the game passes over.
core::result<edited> set_boxes(const conversation& talk, const json& boxes);

} // namespace starspeed::studio::talk
