#pragma once
// A folder of its own for one run of the game, taken away with all in it.

#include <filesystem>
#include <random>
#include <string>
#include <system_error>

namespace starspeed::studio {

class scratch {
public:
    scratch() {
        std::random_device random;
        std::error_code error;
        for (int tries = 0; tries < 64 && dir_.empty(); ++tries) {
            const auto at = std::filesystem::temp_directory_path(error) /
                            ("starspeed-studio-" + std::to_string(random()));
            if (std::filesystem::create_directory(at, error))
                dir_ = at;
        }
    }
    ~scratch() {
        std::error_code ignored;
        if (!dir_.empty())
            std::filesystem::remove_all(dir_, ignored);
    }
    scratch(const scratch&) = delete;
    scratch& operator=(const scratch&) = delete;
    /// Empty where none could be made.
    const std::filesystem::path& dir() const { return dir_; }

private:
    std::filesystem::path dir_;
};

} // namespace starspeed::studio
