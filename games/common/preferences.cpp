#include "games/common/preferences.h"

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
        std::fprintf(stderr, "warning: the settings were not saved: %s\n", written.error().message.c_str());
        return;
    }
    saved_ = values_;
}

} // namespace starspeed::games
