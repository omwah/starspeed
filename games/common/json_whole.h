#pragma once
// The reading of whole numbers from JSON, shared by the readers of a game's files and saved games.
#include <cstdint>
#include <limits>
#include <nlohmann/json.hpp>

namespace starspeed::games::common {

/// Whether `value` is a whole number from `least` to `most`. A number past what a signed 64-bit
/// number holds is too large, not one that wraps round (18446744073709551615 is not -1), and a
/// float is not a whole number even where it has no fraction.
inline bool is_whole_in(const nlohmann::json& value, long long least, long long most) {
    if (!value.is_number_integer())
        return false;
    if (value.is_number_unsigned() &&
        value.get<std::uint64_t>() >
            static_cast<std::uint64_t>(std::numeric_limits<long long>::max()))
        return false;
    const auto n = value.get<long long>();
    return n >= least && n <= most;
}

} // namespace starspeed::games::common
