#include "games/dos16/present/kept_models.h"

#include "render/renderer.h"

#include <algorithm>

namespace starspeed::games::present {

namespace {
constexpr int width = 320, height = 200;
}

void kept_models::clear() {
    under_.clear();
    views_.clear();
}

void kept_models::under(std::span<const std::uint8_t> pixels) {
    under_.assign(pixels.begin(), pixels.end());
    under_.resize(static_cast<std::size_t>(width * height));
    views_.clear();
}

void kept_models::view(const view3d& v) {
    views_.push_back({v, {}});
}

void kept_models::model(const draw_object& object) {
    if (views_.empty())
        return;
    views_.back().objects.push_back(
        {object, std::vector<std::int16_t>(object.animation.begin(), object.animation.end())});
}

bool kept_models::draw(render::renderer& r, presentation* from, model_painter& painter) {
    if (empty() || !from || !from->draws_meshes())
        return false;
    const int per_unit = std::max(1, from->pixels_per_unit(core::layout_space{}));
    layer_.start(width * per_unit, height * per_unit);
    for (const auto& v : views_) {
        paint_target target{under_.data(), width};
        target.rgba = layer_.pixels();
        target.width = layer_.width(), target.height = layer_.height();
        target.per_unit = per_unit;
        target.layer = &layer_;
        painter.begin(v.view, target);
        for (const auto& kept : v.objects) {
            auto object = kept.object;
            object.animation = kept.animation;
            painter.draw(object);
        }
        painter.end();
    }
    content::image picture;
    picture.width = width;
    picture.height = height;
    picture.pixels = under_;
    r.draw_sprite({}, 0, 0, picture);
    r.place_layer({}, 0, 0, width, height, layer_);
    return true;
}

} // namespace starspeed::games::present
