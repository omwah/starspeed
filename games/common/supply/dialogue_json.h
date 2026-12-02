#pragma once
// A conversation's words as JSON: what each node says and what the player can answer, in the form
// the translator screen asks for them (the original games' node-and-pool structure).

#include "core/error.h"
#include "formats/original/dialog_bin.h"

#include <cstddef>
#include <string>
#include <string_view>

namespace starspeed::games::supply {

/// The most nodes and labels a file may have: a reader's bounds.
constexpr std::size_t dialogue_most_nodes = 1024;
constexpr std::size_t dialogue_most_labels = 1024;

/// Reads a conversation's words from `text` (the file named `where`):
///
///     {"speaker": "Name", "species": 4, "face": 2,
///      "labels": ["What the player can say.", ...],
///      "nodes": [{"name": "start", "prose": ["a line", "another"], "left": [0, 2], "right":
///      ["Leave"]}]}
///
/// `labels` is the pool of what the player can say; the texts of the pool are the labels first, in
/// order, then each node's prose, so that a label's number is its place in the list. A node's
/// `prose` is a text or a list of lines (joined with carriage returns, as the original's texts
/// are); `left` and `right` are lists of labels, each given by its number or by its text (the
/// first label with that text). A node may leave `left` out: its left-hand choices are then those
/// of the conversation's graph. `speaker`, `species`, `face` and a node's `name` are documentation
/// the reader checks and does not use. Text is printable ASCII. A key not named here, a value of
/// the wrong kind, a label that is not in the list, more choices than `limits` allow or more text
/// than a pool holds is refused, naming `where` and the place.
core::result<formats::dialog_bin> read_dialogue_json(std::string_view text,
                                                     const std::string& where,
                                                     formats::dialog_limits limits = {});

} // namespace starspeed::games::supply
