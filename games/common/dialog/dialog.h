#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include "content/content.h"
#include "core/error.h"

namespace starspeed::games::dialog {

/// A test on a variable: `variable <op> value`. A missing variable counts as 0.
struct condition {
    enum class op { eq, ne, lt, le, gt, ge };
    std::string variable;
    op comparison = op::eq;
    std::int64_t value = 0;
};

/// A change to a variable made when a choice is taken or a node is entered.
struct effect {
    enum class kind { set, add };
    std::string variable;
    kind what = kind::set;
    std::int64_t value = 0;
};

/// One thing the player can say.
struct choice {
    std::string text;     ///< a string id, resolved through the game's string table
    std::string target;   ///< node to go to; empty ends the conversation
    std::vector<condition> when;  ///< the choice is offered only if all hold
    std::vector<effect> effects;
};

/// A point in a conversation: what the other party says and what the player can answer.
struct node {
    std::string id;
    std::string text;               ///< string id of what is said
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
///                                      "when": [ { "var": "standing.fel", "op": ">=", "value": 0 } ],
///                                      "effects": [ { "var": "standing.fel", "add": 1 } ] } ] },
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

}  // namespace starspeed::games::dialog
