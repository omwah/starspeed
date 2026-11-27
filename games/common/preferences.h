#pragma once

#include "settings/settings.h"

#include <filesystem>
#include <functional>
#include <vector>

namespace starspeed::games {

/// The player's settings while the game runs: what they are, who is to be told when one changes, and the file that
/// remembers them.
class preferences {
public:
    using listener = std::function<void(const settings::settings&)>;

    /// `values` are those in force from the start (the file's, with what the command line says over them: that is not
    /// written unless it is changed here). `file` is where changes are kept (empty: nowhere).
    explicit preferences(settings::settings values, std::filesystem::path file = {});

    const settings::settings& values() const { return values_; }

    /// Tells `apply` the values now and after every change.
    void listen(listener apply);

    /// Changes the values; everyone listening hears of it.
    void change(const std::function<void(settings::settings&)>& alter);

    /// Writes what has been changed since the last save into the file. A failure is said on the error stream, and the
    /// changes are tried again at the next save.
    void save();

    /// The largest window size (as a multiple of 320x200) that the screen has room for.
    int largest_scale() const { return largest_scale_; }
    void set_largest_scale(int scale) { largest_scale_ = scale; }

private:
    settings::settings values_, saved_;
    std::filesystem::path file_;
    std::vector<listener> listeners_;
    int largest_scale_ = 6;
};

} // namespace starspeed::games
