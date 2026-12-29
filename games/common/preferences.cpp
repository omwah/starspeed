#include "games/common/preferences.h"

#include "core/words.h"
#include "settings/settings_file.h"

#include <cstdio>
#include <utility>

namespace starspeed::games {

preferences::preferences(settings::settings values, std::filesystem::path file)
    : values_(std::move(values)), saved_(values_), file_(std::move(file)) {}

void preferences::listen(listener apply) {
    apply(values_);
    listeners_.push_back(std::move(apply));
}

void preferences::change(const std::function<void(settings::settings&)>& alter) {
    alter(values_);
    for (const auto& apply : listeners_)
        apply(values_);
}

void preferences::save() {
    if (file_.empty())
        return;
    if (const auto written = settings::save_settings(file_, saved_, values_); !written) {
        std::fputs(
            core::tr("preferences.warning_settings_were_not_saved", {written.error().message})
                .c_str(),
            stderr);
        return;
    }
    saved_ = values_;
}

} // namespace starspeed::games
