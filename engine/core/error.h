#pragma once

#include <expected>
#include <string>
#include <utility>

namespace starspeed::core {

/// Broad failure categories, so callers can react without parsing messages.
enum class errc {
    not_found,    ///< a file, mod or entry does not exist
    bad_format,   ///< input exists but is malformed
    invalid,      ///< a well-formed request that cannot be satisfied (conflict, cycle, ...)
    unsupported,  ///< a recognised but unsupported version or feature
    io,           ///< the operating system reported an I/O failure
};

/// An expected, recoverable failure. Returned inside `std::expected`; the
/// engine reserves exceptions for programmer errors and broken invariants.
struct error {
    errc code;
    std::string message;
};

template <class T>
using result = std::expected<T, error>;

/// Shorthand for `return fail(errc::..., "...")`.
inline std::unexpected<error> fail(errc code, std::string message) {
    return std::unexpected<error>(error{code, std::move(message)});
}

}  // namespace starspeed::core
