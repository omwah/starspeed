#pragma once

#include <filesystem>

namespace starspeed::core {

/// The folder the running program's file is in, where what it brings is put beside it. Empty where
/// the system does not say.
std::filesystem::path program_folder();

} // namespace starspeed::core
