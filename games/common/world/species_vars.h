#pragma once
// The variables of a species' record and counters, found by the species' name: what code names a
// species with, so that its number is only ever the game data's.
#include <functional>
#include <string>
#include <string_view>

namespace starspeed::games::common {

class species_vars {
public:
    /// @param number_of the number of the species of a name (0: the game has no such species)
    explicit species_vars(std::function<int(std::string_view)> number_of)
        : number_of_(std::move(number_of)) {}

    int number(std::string_view species) const { return number_of_(species); }
    /// The variable of a field of a species' record, `species.<number>.<field>`.
    std::string operator()(std::string_view species, std::string_view field) const {
        return named("species.", species).append(field);
    }
    /// One of a species' counters, `tally.<number>.<index>`.
    std::string tally(std::string_view species, int index) const {
        return named("tally.", species).append(std::to_string(index));
    }

private:
    std::string named(std::string head, std::string_view species) const {
        return head.append(std::to_string(number(species))).append(".");
    }
    std::function<int(std::string_view)> number_of_;
};

} // namespace starspeed::games::common
