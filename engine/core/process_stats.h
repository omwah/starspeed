#pragma once
/// What the machine is and what this process has used of it, for reports of speed. Nothing that
/// names the machine or its user is told.

#include <cstdint>
#include <string>

namespace starspeed::core {

/// The operating system's kind ("Linux", "Windows").
std::string os_name();
/// The processor's name as it gives it (empty: unknown).
std::string cpu_name();
/// The threads it runs at once (0: unknown).
unsigned cpu_threads();
/// The machine's memory in MiB (0: unknown).
std::uint64_t ram_mib();
/// The most memory this process has held at once, in MiB (0: unknown). Not the GPU's.
std::uint64_t peak_memory_mib();

} // namespace starspeed::core
