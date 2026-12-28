#pragma once
// A change to a JSON text that leaves the rest of the text as it was: only the value changed, added
// or taken away is written again, so that a file laid out by hand keeps its layout, its order and
// its numbers' spelling.
//
// A place is a path of parts with `/` between, as `bodies/tug/at` or `/sky/stars`: a key of an
// object; in a list, an index from 0, or the `id` (else the `name`) of one of its objects. A `/` in
// a key is written `~1`, and `~0` stands for a `~` that a `0` or a `1` follows.

#include "core/error.h"

#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::studio {

/// The parts of a place, each as the key it names.
std::vector<std::string> place_parts(std::string_view at);

/// A key as a part of a place.
std::string place_part(std::string_view key);

/// The place the first `count` parts lead to.
std::string place_of_parts(const std::vector<std::string>& parts, std::size_t count);

/// `value` on one line, with a space after each comma and colon.
std::string one_line(const nlohmann::ordered_json& value);

/// Whether the lists and objects of `text` go deeper inside each other than the studio takes (it
/// goes down a level a call for each, so what comes from outside is judged before it is read).
bool nests_too_deep(std::string_view text);

/// `text` as a value. Refused: what is not JSON, a key given twice in one object, lists and
/// objects more than 256 deep.
core::result<nlohmann::ordered_json> parse_json(std::string_view text);

/// The value at `at` of `text`.
core::result<nlohmann::ordered_json> json_at(std::string_view text, std::string_view at);

/// The value at `at` of `text` as it is spelled there.
core::result<std::string> json_spelled_at(std::string_view text, std::string_view at);
/// `text` with what is there at `at` spelled `spelled`, which is JSON.
core::result<std::string> json_spell(std::string_view text, std::string_view at,
                                     std::string_view spelled);

/// `text` with the value at `at` made `value`. A key the object has not is added after its last
/// one; in a list, the part `-` adds after the last element. The place's parent must be there.
core::result<std::string> json_set(std::string_view text, std::string_view at,
                                   const nlohmann::ordered_json& value);

/// `text` with the object `value` after the last element of the list at `list`, a member to a line
/// where that element has a line for each, and the lists and objects in it likewise where that
/// element's are laid out so.
core::result<std::string> json_append_alike(std::string_view text, std::string_view list,
                                            const nlohmann::ordered_json& value);

/// `text` with the elements `values`, each on one line, in place of the `count` elements from
/// `first` on of the list at `list` (one at least of each). What is around them stays as it is.
core::result<std::string> json_replace(std::string_view text, std::string_view list,
                                       std::size_t first, std::size_t count,
                                       const std::vector<nlohmann::ordered_json>& values);

/// `text` without the member or element at `at`.
core::result<std::string> json_remove(std::string_view text, std::string_view at);

} // namespace starspeed::studio
