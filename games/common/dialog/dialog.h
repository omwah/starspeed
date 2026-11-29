#pragma once

#include "content/content.h"
#include "core/error.h"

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
/// second variable. A missing variable counts as 0.
struct condition {
    enum class op { eq, ne, lt, le, gt, ge };
    std::string variable;
    op comparison = op::eq;
    std::int64_t value = 0;
    std::string other;      ///< if set, compared instead of `value`
    std::int64_t mask = -1; ///< the variable is ANDed with this before the comparison
};

/// A change to a variable made when a choice is taken or a node is entered.
/// A run of the picture's palette shown in place of another: `count` colours from `from` on, at `to`.
struct colour_run {
    std::uint8_t to = 0, from = 0, count = 0;
};

/// The Cicisbeo of the first two clusters show how they regard the ship in the colours of their picture:
/// the runs for a standing (none below 7, nor past 24; the byte is read as a signed number).
inline std::vector<colour_run> standing_colours(std::uint8_t standing) {
    switch ((static_cast<std::int8_t>(standing) - 1) / 6) {
    case 1: return {{0x21, 0x26, 4}, {0x30, 0x40, 16}};
    case 2: return {{0x21, 0x2B, 4}, {0x30, 0x50, 16}};
    case 3: return {{0x21, 0x71, 4}, {0x30, 0x60, 16}};
    default: return {};
    }
}

/// A system of the cluster as a conversation sees it when it picks a species for the ship to seek out.
struct seen_system {
    int species = 0;
    bool free = false;     ///< not yet taken from its species
    std::uint8_t mark = 0; ///< the header byte after the visit mark
};

/// A species the Zor of Hyperspeed speak of: systems are drawn, at most `tries` of them, until one is free and of a species
/// not in `unnamed`. -1 if none was drawn.
inline int draw_other_species(const std::vector<seen_system>& systems, const std::vector<int>& unnamed, int tries,
                           const std::function<unsigned()>& next) {
    for (int i = 0; i < tries && !systems.empty(); ++i) {
        const auto& s = systems[next() % systems.size()];
        if (s.free && std::find(unnamed.begin(), unnamed.end(), s.species) == unnamed.end())
            return s.species;
    }
    return -1;
}

/// The system the Thoth of Hyperspeed's fourth cluster send the ship to: the first after the system numbered `last`
/// (going round the cluster) that is free and of one of the species in `wanted`. -1 if the cluster has none such.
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

/// The species the Thoth of the third cluster send the ship after: systems are drawn until one is
/// free, marked 2, and of a species they will name. -1 if the cluster has none such.
inline int draw_scout_target(const std::vector<seen_system>& systems, const std::function<unsigned()>& next) {
    const auto fits = [](const seen_system& s) {
        for (const int species : {22, 11, 19, 16, 20, 1, 0})
            if (s.species == species)
                return false;
        return s.free && s.mark == 2;
    };
    bool any = false;
    for (const auto& s : systems)
        any = any || fits(s);
    while (any) {
        const auto& s = systems[next() % systems.size()];
        if (fits(s))
            return s.species;
    }
    return -1;
}

struct effect {
    enum class kind { set, add, copy, clamp };
    std::string variable;
    kind what = kind::set;
    std::int64_t value = 0; ///< for `set` and `add`; for `clamp`, the lowest value allowed
    std::string source;     ///< for `copy`: the variable to copy from
    std::int64_t high = 0;  ///< for `clamp`: the highest value allowed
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
///         "greeting": { "text": "fel.greeting",
///                       "choices": [ { "text": "fel.peace", "target": "peace",
///                                      "when": [ { "var": "standing.fel", "op": ">=", "value": 0 }
///                                      ], "effects": [ { "var": "standing.fel", "add": 1 } ] } ]
///                                      },
///         "peace": { "text": "fel.thanks" } } }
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

/// Evaluates conditions against variable values.
bool holds(const condition& c, const std::map<std::string, std::int64_t>& variables);
void apply(const effect& e, std::map<std::string, std::int64_t>& variables);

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
    bool ends = false; ///< entering this state ends the conversation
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
    };
    /// If not empty, the lines that hold take the place of the node's left list; `choices` are then the buttons.
    std::vector<line> list;
    /// The figures set into the node's words, one at each "[": the variables they come from.
    std::vector<std::string> figures;
    std::string entry_var; ///< if set, the option highlighted first is this variable's value
    std::string continue_to;          ///< if set, any option leads here (the node is only read)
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

struct conversation {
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

///     { "bin": "fel1.bin",
///       "on_start": [ "update_treaty:fel" ],
///       "start": [ { "when": [ { "var": "fel.treaty", "op": "==", "value": 2 } ], "state": "greet"
///       },
///                  { "state": "negotiate" } ],
///       "states": {
///         "greet": { "node": 0, "entry": 1, "music": 1, "remember": true,
///                    "choices": [ { "target": "info" }, { "target": "$end" } ] },
///         "info":  { "switch": [ { "when": [ ... ], "target": "..." }, { "target": "..." } ] },
///         "parting": { "node": 8, "continue": "$end", "on_enter": [ { "var": "x", "add": 6 } ] },
///         "done": { "end": true } } }
core::result<conversation> parse_conversation(const nlohmann::json& document);

/// Walks a conversation. Variables live outside, as for `runner`; actions are game-defined.
class conversation_runner {
public:
    using action_fn = std::function<void(const std::string& action,
                                         std::map<std::string, std::int64_t>& variables)>;

    /// Starts the conversation: runs the start actions, picks the first state and enters it.
    conversation_runner(const conversation& c, std::map<std::string, std::int64_t>& variables,
                        action_fn actions = nullptr);

    bool finished() const { return current_ == nullptr; }
    const conv_state* current() const { return current_; }
    /// The dialogue-file node the current state shows (its `node`, plus its `node_var` if any), or
    /// -1.
    int node() const;
    /// The option highlighted first.
    int entry() const;
    /// The lines of the current state's own list that are shown, as places in its `list`.
    const std::vector<std::size_t>& lines() const { return lines_; }
    /// `prose` with the current state's figures set into it: the character after each "[" becomes the next one's digit,
    /// as the original writes it there.
    std::string filled(std::string prose) const;
    /// The tune variant for the current state (its `music`, plus its `music_var` if any).
    int music() const;
    const std::string& previous() const { return previous_; }
    /// Takes option `n` of the current state's node. @return false if there is no such option.
    bool choose(std::size_t n);
    /// Enters a state as if the conversation had come to it (for scripts and tests).
    void jump(const std::string& id) { enter(id); }
    /// Every state's node, so a caller can check the dialogue file has them.
    static std::vector<int> nodes_used(const conversation& c);

private:
    void enter(const std::string& id);
    void run_actions(const std::vector<std::string>& actions);
    void refresh_derived();
    void finish();
    bool ended_ = false;

    const conversation* conv_;
    std::map<std::string, std::int64_t>* variables_;
    action_fn actions_;
    const conv_state* current_ = nullptr;
    std::string previous_; ///< the last state with `remember` set
    std::vector<std::size_t> lines_;
};

} // namespace starspeed::games::dialog
