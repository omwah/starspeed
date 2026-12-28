#pragma once
// The unit each value of a ship, a craft or a part is written in, and what it comes to in units a
// person knows.

#include <optional>
#include <string>

namespace starspeed::studio {

/// The unit a value is written in, as the key of its words (empty: it counts something).
std::string unit_of(std::string name, const std::string& file);

/// What a unit of `unit_of` is, in words ("In frames, 15 to a second"); empty for none.
std::string unit_words(const std::string& unit);

/// An amount in seconds, metres, `metres_a_second`, `metres_a_second_each_second`, degrees or
/// `degrees_a_second`.
struct known_amount {
    std::string unit;
    double amount = 0;
};

/// What `value`, as it is in a fight, comes to by the clock of the fights; none for a unit that is
/// a person's already.
std::optional<known_amount> in_known_units(const std::string& unit, double value);

/// "0.4 seconds"
std::string known_words(const known_amount& amount);

} // namespace starspeed::studio
