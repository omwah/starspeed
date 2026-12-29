#pragma once
/// What of the effects of a blow or a blast (their pictures, dots and lines, which are drawn over
/// the finished picture) the hulls of the view hide: the depths of the meshes of the picture,
/// looked up where the effects are drawn and nowhere else. Only drawn: nothing of a fight reads it.
#include "engine/render/renderer.h"
#include "games/common/present/presentation.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <memory>
#include <utility>
#include <vector>

namespace starspeed::games::screens {

class hull_cover {
public:
    /// Takes the meshes of the picture just drawn (null: nothing is hidden).
    void take(std::shared_ptr<const present::mesh_depths> meshes) {
        meshes_ = std::move(meshes);
        area_ = {};
        nearest_ = none;
    }
    void clear() { take(nullptr); }
    bool ready() const { return meshes_ != nullptr; }

    /// Works out the depths over `units` of the screen: what is asked after is in them.
    void look_at(const render::rect& units) {
        area_ = {};
        nearest_ = none;
        if (!meshes_)
            return;
        const int k = meshes_->per_unit();
        const int left = std::max(0, units.x * k), top = std::max(0, units.y * k);
        const int right = std::min(meshes_->width(), (units.x + units.w) * k),
                  bottom = std::min(meshes_->height(), (units.y + units.h) * k);
        if (left >= right || top >= bottom)
            return;
        area_ = {left, top, right - left, bottom - top};
        meshes_->over(area_, depths_);
        nearest_ = *std::ranges::max_element(depths_);
    }
    /// What hides a thing `ahead` units ahead of the eye. (`depths` is null where nothing can.)
    render::hidden_by hiding(std::int64_t ahead) const {
        if (!meshes_ || area_.w <= 0)
            return {};
        const float own = meshes_->at(static_cast<double>(std::max<std::int64_t>(1, ahead)));
        if (!(nearest_ > own))
            return {};
        return {area_, meshes_->per_unit(), depths_.data(), own};
    }

private:
    static constexpr float none = -std::numeric_limits<float>::infinity();
    std::shared_ptr<const present::mesh_depths> meshes_;
    render::rect area_{};
    std::vector<float> depths_;
    float nearest_ = none;
};

} // namespace starspeed::games::screens
