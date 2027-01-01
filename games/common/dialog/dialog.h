#pragma once

#include "content/content.h"
#include "core/error.h"
#include "games/common/dialog/colour_run.h"
#include "games/common/world/text_variables.h"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::dialog {

/// A test on a variable: `variable <op> value`, or `variable <op> other` when `other` names a
/// second variable. A missing variable counts as 0. A test of text (`"value"` a string) compares
/// the variable's text, `==` or `!=` alone: a variable that holds no text has the empty text.
struct condition {
    enum class op { eq, ne, lt, le, gt, ge };
    std::string variable;
    op comparison = op::eq;
    std::int64_t value = 0;
    std::string other;      ///< if set, compared instead of `value`
    std::int64_t mask = -1; ///< the variable is ANDed with this before the comparison
    bool of_text = false;   ///< compares the variable's text with `text`
    std::string text{};
};

/// A system of the cluster as a conversation sees it when it picks a species for the ship to seek out.
struct seen_system {
    int species = 0;
    bool free = false;     ///< not yet taken from its species
    std::uint8_t mark = 0; ///< the header byte after the visit mark
};

/// A species a conversation speaks of: systems are drawn, at most `tries` of them, until one is
/// free and of a species not in `unnamed`. -1 if none was drawn.
inline int draw_other_species(const std::vector<seen_system>& systems, const std::vector<int>& unnamed, int tries,
                           const std::function<unsigned()>& next) {
    for (int i = 0; i < tries && !systems.empty(); ++i) {
        const auto& s = systems[next() % systems.size()];
        if (s.free && std::find(unnamed.begin(), unnamed.end(), s.species) == unnamed.end())
            return s.species;
    }
    return -1;
}

/// The system a conversation sends the ship to: the first after the system numbered `last`
/// (going round the cluster) that is free and of one of the species in `wanted`. -1 if the cluster
/// has none such.
inline int next_target_system(const std::vector<seen_system>& systems, int last, const std::vector<int>& wanted) {
    const int count = static_cast<int>(systems.size());
    int k = last;
    for (int i = 0; i < count; ++i) {
        k = k + 1 >= count || k + 1 < 0 ? 0 : k + 1;
        const auto& s = systems[static_cast<std::size_t>(k)];
        if (s.free && std::find(wanted.begin(), wanted.end(), s.species) != wanted.end())
            return k;
    }
    return -1;
}

/// A change to a variable made when a choice is taken or a node is entered. `set_text` (a `set` of
/// a string) makes the variable hold text; every other kind leaves it a number, but `copy`, which
/// copies a text as a text.
struct effect {
    enum class kind { set, add, copy, clamp, set_text };
    std::string variable;
    kind what = kind::set;
    std::int64_t value = 0; ///< for `set` and `add`; for `clamp`, the lowest value allowed
    std::string source;     ///< for `copy`: the variable to copy from
    std::int64_t high = 0;  ///< for `clamp`: the highest value allowed
    std::string text{};     ///< for `set_text`
};

/// One thing the player can say.
struct choice {
    std::string text;            ///< a string id, resolved through the game's string table
    std::string target;          ///< node to go to; empty ends the conversation
    std::vector<condition> when; ///< the choice is offered only if all hold
    std::vector<effect> effects;
};

/// A point in a conversation: what the other party says and what the player can answer.
struct node {
    std::string id;
    std::string text; ///< string id of what is said
    std::vector<effect> on_enter;
    std::vector<choice> choices;
    /// A node with no choices continues here (or ends if empty) once read.
    std::string next;
};

/// A conversation as data: nodes and a start. The graph holds structure and string ids only;
/// all text comes from the string table, so nothing of the original is in the file.
///
///     { "start": "greeting",
///       "nodes": {
///         "greeting": { "text": "alien.greeting",
///                       "choices": [ { "text": "alien.peace", "target": "peace",
///                                      "when": [ { "var": "standing.alien", "op": ">=", "value": 0
///                                      }
///                                      ], "effects": [ { "var": "standing.alien", "add": 1 } ] } ]
///                                      },
///         "peace": { "text": "alien.thanks" } } }
class graph {
public:
    std::string start;
    std::map<std::string, node> nodes;

    const node* find(const std::string& id) const {
        auto it = nodes.find(id);
        return it == nodes.end() ? nullptr : &it->second;
    }
};

/// Reads a graph from JSON; every target must name an existing node.
core::result<graph> parse_graph(const nlohmann::json& document);

/// Reads a list of conditions as a conversation's `when` writes them. `where` names the place in an
/// error's message.
core::result<std::vector<condition>> read_conditions(const nlohmann::json& list,
                                                     const std::string& where);
/// Evaluates conditions against variable values (and their texts, where given: without them no
/// variable holds text).
bool holds(const condition& c, const std::map<std::string, std::int64_t>& variables,
           const text_map* texts = nullptr);
/// Applies an effect. A text it would set past the ceilings of the variables' texts is not set,
/// and the error output says so. Without `texts` an effect of text does nothing.
void apply(const effect& e, std::map<std::string, std::int64_t>& variables,
           text_map* texts = nullptr);

/// Walks a graph. Variables live outside (the game's world), so conversations change the game.
class runner {
public:
    /// @param variables the values conditions read and effects change; must outlive the runner.
    runner(const graph& g, std::map<std::string, std::int64_t>& variables);

    bool finished() const { return current_ == nullptr; }
    const node* current() const { return current_; }
    /// Indices into the current node's choices that are offered now.
    std::vector<std::size_t> offered() const;
    /// Takes the `n`th offered choice (position in `offered()`). @return false if out of range.
    bool choose(std::size_t n);
    /// For a node with no choices: continues to its `next` node, or ends.
    void advance();

    /// The ids of every string the graph can show, so a pack can be checked against its text.
    static std::vector<std::string> string_ids(const graph& g);

private:
    void enter(const std::string& id);
    const graph* graph_;
    std::map<std::string, std::int64_t>* variables_;
    const node* current_ = nullptr;
};

// ---------------------------------------------------------------------------------------------
// Scripted conversations
//
// The original's conversations are small state machines. Each state shows one numbered node of the
// species' dialogue file (what the alien says, and a fixed list of options) and maps the option the
// player picks to the next state, possibly changing some variables on the way. This model keeps
// that shape and holds no text: the node's prose and option labels come from the dialogue file.
// ---------------------------------------------------------------------------------------------

/// Where a choice leads.
struct conv_choice {
    std::string target; ///< a state id, "$previous" (the last menu state), or "$end"
    std::vector<effect> effects;
    std::vector<std::string> actions; ///< named game actions to run when this choice is taken
};

/// One of a conversation's states.
struct conv_state {
    std::string id;
    /// Entering this state ends the conversation, once its `on_enter` and its `enter_actions` are
    /// done (and before the `on_end` rules). Nothing else of it is used.
    bool ends = false;
    /// A state with no node of its own: goes to the first branch whose conditions hold.
    struct branch {
        std::vector<condition> when;
        std::string target;
    };
    std::vector<branch> branches;

    int node = -1;         ///< the dialogue file's node shown here
    std::string node_var;  ///< if set, the node shown is `node` plus this variable's value
    std::string music_var; ///< if set, the tune variant is `music` plus this variable's value
    int entry = 0;         ///< the option highlighted first
    int music = 0;         ///< the tune variant played while it is shown
    bool remember = false; ///< entering it records it as the "previous" menu state
    std::vector<effect> on_enter;
    std::vector<std::string> enter_actions;
    std::vector<conv_choice> choices; ///< by option number: the left list, then the buttons
    /// A line of a left list the talk builds as it goes: the text (counted from the start of the dialogue file's texts)
    /// shown while the conditions hold, and what choosing it does.
    struct line {
        int text = 0;
        std::vector<condition> when;
        conv_choice choice;
        /// If set, a script gives the answers that stand here (`name` or `name:argument`, as an
        /// action is named), as many as it likes: `choice` is then done for each of them, before
        /// the answer's own, and its target is for those that give none.
        std::string from{};
    };
    /// If not empty, the lines that hold take the place of the node's left list; `choices` are then the buttons.
    std::vector<line> list;
    /// The figures set into the node's words, one at each "[": the variables they come from.
    std::vector<std::string> figures;
    std::string entry_var; ///< if set, the option highlighted first is this variable's value
    std::string continue_to;          ///< if set, any option leads here (the node is only read)
    /// Who says the node's words, by the id of an object of the room the talk is shown in (empty:
    /// the one talked to). It may have "{name}" in it.
    std::string speaker;
    /// The look of a 3D model that says the node's words, by the name its list of models gives it
    /// (empty: its own). It may have "{name}" in it.
    std::string expression;
    /// The node goes on to `continue_to` by itself after so many ticks (0: after the time its
    /// words take to read, `reading_ticks`), or sooner at a key. None: it waits for the player.
    std::optional<int> goes_on;
};

struct start_rule {
    std::vector<condition> when;
    std::string state;
};

/// A variable computed from another: `(of + add) / div`, truncating toward zero (as the original's
/// integer arithmetic does). Refreshed before conditions are tested.
struct derived_var {
    std::string of;
    std::int64_t add = 0;
    std::int64_t div = 1;
    /// More variables added to `of` before anything else is done (a count over several bytes).
    std::vector<std::string> plus;
    /// If not empty, the value is `table[sum]` for a sum inside it, and `sum - tail` beyond it (a
    /// computed tune: the original's function of a count).
    std::vector<std::int64_t> table;
    std::int64_t tail = 0;
};

/// Assignments made before the first state is chosen: when every condition holds, the effects
/// apply, and the actions run.
struct init_rule {
    std::vector<condition> when;
    std::vector<effect> effects;
    std::vector<std::string> actions;
};

/// Run once when the conversation ends: when the conditions hold, the effects apply and the actions
/// run.
struct end_rule {
    std::vector<condition> when;
    std::vector<effect> effects;
    std::vector<std::string> actions;
};

/// What the words and the answers of a conversation write as "{name}": a variable's text, or its
/// number.
struct insert {
    std::string variable;
    std::string thousands; ///< what stands between the thousands of a number (empty: nothing)
};

struct conversation {
    /// What "{name}" stands for, by name. A name that is not here is shown as it is written.
    std::map<std::string, insert> inserts;
    /// The names shown for those who speak for a state (`conv_state::speaker`), by object id.
    std::map<std::string, std::string> speakers;
    std::vector<end_rule> on_end;
    std::vector<init_rule> init;
    /// Variables the game must fill in before the conversation starts (counts taken over the
    /// world, such as `systems.free.2+3`).
    std::vector<std::string> world_inputs;
    /// Nodes whose `%s` is the name of a species: the node number, and the variable holding the species' place in the
    /// list of names (its number less 2).
    std::map<int, std::string> insert_species;
    std::map<std::string, derived_var> derived;
    std::string bin; ///< the dialogue file the nodes come from
    std::vector<std::string> on_start_actions;
    std::vector<start_rule> start; ///< the first rule whose conditions hold picks the first state
    std::map<std::string, conv_state> states;

    const conv_state* find(const std::string& id) const {
        auto it = states.find(id);
        return it == states.end() ? nullptr : &it->second;
    }
};

///     { "bin": "alien1.bin",
///       "on_start": [ "update_treaty:alien" ],
///       "start": [ { "when": [ { "var": "alien.treaty", "op": "==", "value": 2 } ], "state":
///       "greet"
///       },
///                  { "state": "negotiate" } ],
///       "states": {
///         "greet": { "node": 0, "entry": 1, "music": 1, "remember": true,
///                    "choices": [ { "target": "info" }, { "target": "$end" } ] },
///         "info":  { "switch": [ { "when": [ ... ], "target": "..." }, { "target": "..." } ] },
///         "parting": { "node": 8, "continue": "$end", "on_enter": [ { "var": "x", "add": 6 } ] },
///         "done": { "end": true },
///         "deal": { "end": true, "actions": [ "trade" ] } } }
core::result<conversation> parse_conversation(const nlohmann::json& document);

/// The ticks (70 a second) a node that goes on by itself is shown for: 70, and 4 for each letter.
constexpr int reading_ticks(int letters) {
    return 70 + 4 * std::max(letters, 0);
}

/// `number` as an insert shows it: in full, with `thousands` between its thousands.
std::string number_words(std::int64_t number, const std::string& thousands);
/// `text` with each "{name}" of `words` in it replaced. What is put in is not looked through again,
/// and a "{name}" that is not in `words` stays as it is.
std::string fill_names(const std::string& text, const std::map<std::string, std::string>& words);

/// What each "{name}" of the conversation's words stands for, with the variables as they are.
std::map<std::string, std::string> names_of(const conversation& c,
                                            const std::map<std::string, std::int64_t>& variables,
                                            const text_map& texts);

/// An answer a script gives for a line of a state's list (`conv_state::line::from`).
struct given_answer {
    std::string text;
    /// What taking it does. An empty target is the line's.
    conv_choice choice;
};
/// Asks for the answers of the line named `from` in the state `state`.
using answers_fn =
    std::function<std::vector<given_answer>(const std::string& from, const std::string& state)>;
/// Reads the answers a script gave, a list of `{"text", "target", "effects", "actions"}` written as
/// a graph's lines are, but for `text`, which is the words. `where` names the script's function.
core::result<std::vector<given_answer>> read_answers(const nlohmann::json& list,
                                                     const std::string& where);

/// How a conversation uses a variable, for `starspeed-pack check`: as a number, as a text, or
/// (a `copy`) as whatever another variable is.
struct variable_use {
    enum class as { number, text, same_as };
    std::string variable;
    as kind = as::number;
    std::string other; ///< for `same_as`: the variable copied from
    std::string where; ///< "state 'hub'", "a start rule", ...
    std::string how;   ///< "a condition compares it with a number", ...
};
/// Every use a conversation makes of a variable, in the order of its file's parts.
std::vector<variable_use> variable_uses(const conversation& c);

/// Walks a conversation. Variables live outside, as for `runner`; actions are game-defined.
class conversation_runner {
public:
    using action_fn = std::function<void(const std::string& action,
                                         std::map<std::string, std::int64_t>& variables)>;

    /// Starts the conversation: runs the start actions, picks the first state and enters it.
    /// `texts` holds the variables that hold text (null: the runner keeps its own, which begin
    /// empty).
    /// `answers` gives the answers of the lines a script fills (null: they have none).
    conversation_runner(const conversation& c, std::map<std::string, std::int64_t>& variables,
                        action_fn actions = nullptr, text_map* texts = nullptr,
                        answers_fn answers = nullptr);

    bool finished() const { return current_ == nullptr; }
    const conv_state* current() const { return current_; }
    /// The dialogue-file node the current state shows (its `node`, plus its `node_var` if any), or
    /// -1.
    int node() const;
    /// The option highlighted first.
    int entry() const;
    /// The lines of the current state's own list that are shown, as places in its `list` (the place
    /// of a line a script fills comes once for each of its answers).
    const std::vector<std::size_t>& lines() const { return lines_; }
    /// The words of the shown line `n`, where a script gave them (null: the line's own `text`).
    const std::string* given_text(std::size_t n) const {
        return n < given_.size() && given_[n] ? &given_[n]->text : nullptr;
    }
    /// Whether the current state's list has a line a script fills.
    bool asks_answers() const;
    /// Makes the lines afresh: their conditions are looked at and the scripts asked again.
    void remake_lines();
    /// `prose` with the current state's figures set into it: the character after each "[" becomes
    /// the next one's digit, as the original writes it there. With `drop_marks` the bracket goes
    /// too, and a figure that is no single digit is written in full.
    std::string filled(std::string prose, bool drop_marks = false) const;
    /// The figures `filled` sets into `prose`, as it writes them.
    std::vector<std::string> figures_in(const std::string& prose, bool drop_marks = false) const;
    /// What each "{name}" of the conversation's words stands for now.
    std::map<std::string, std::string> names_now() const;
    /// Who speaks in the current state, by object id, each "{name}" in it filled: empty where it is
    /// the one talked to.
    std::string speaker() const;
    /// The name of who speaks in the current state: empty where it is the one talked to, or where
    /// the conversation gives the speaker no name.
    std::string speaker_name() const;
    /// The look the one who speaks now has (empty: none of the state's).
    std::string expression() const;
    /// The tune variant for the current state (its `music`, plus its `music_var` if any).
    int music() const;
    const std::string& previous() const { return previous_; }
    /// Takes away the offers whose choice runs an action that starts with one of `prefixes`: a
    /// line of a state's own list with such a choice is not shown (a button is the screen's to
    /// leave out; see `hides`).
    void hide_actions(std::vector<std::string> prefixes);
    /// Whether taking the choice runs an action that starts with `prefix`: one of its own, or one
    /// of the state that it ends the conversation in.
    bool asks_for(const conv_choice& choice, std::string_view prefix) const;
    /// Whether the choice runs an action `hide_actions` takes away.
    bool hides(const conv_choice& choice) const;
    /// The choice option `n` of the current state would take: null where it has none.
    const conv_choice* choice_at(std::size_t n) const;
    /// Whether option `n` may be taken now: a line of the state's own list whose conditions no
    /// longer hold is not (the lines shown are then made again); every other option is.
    bool still_holds(std::size_t n);
    /// Takes option `n` of the current state's node. @return false if there is no such option, or
    /// it is a line whose conditions no longer hold (nothing is then applied).
    bool choose(std::size_t n);
    /// Enters a state as if the conversation had come to it (for scripts and tests), one that has
    /// ended too: it then ends again.
    void jump(const std::string& id);
    /// Puts the conversation at the state `id` as a loaded game has it, with `previous` as the last
    /// state that was remembered: what entering the state does (its effects, its actions) is not
    /// done again, the saved game's variables already hold it. False (nothing changes) if there is
    /// no such state, or it is one that ends the conversation.
    bool resume(const std::string& id, std::string previous);
    /// Every state's node, so a caller can check the dialogue file has them.
    static std::vector<int> nodes_used(const conversation& c);

private:
    void enter(const std::string& id);
    void run_actions(const std::vector<std::string>& actions);
    void refresh_derived();
    void make_lines();
    void finish();
    bool ended_ = false;

    const conversation* conv_;
    std::map<std::string, std::int64_t>* variables_;
    text_map own_texts_;
    text_map* texts_;
    action_fn actions_;
    const conv_state* current_ = nullptr;
    std::string previous_; ///< the last state with `remember` set
    answers_fn answers_;
    std::vector<std::size_t> lines_;
    std::vector<std::optional<given_answer>> given_; ///< beside `lines_`: the scripts' answers
    std::vector<std::string> hidden_;
};

} // namespace starspeed::games::dialog
