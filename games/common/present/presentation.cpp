#include "games/common/present/presentation.h"

#include "render/indexed_renderer.h"

namespace starspeed::games::present {

namespace {

/// The original games' software renderer.
class original_painter final : public model_painter {
public:
    explicit original_painter(const space3d::trig& trig) : renderer_(trig) {}

    void begin(const view3d& view, paint_target target) override {
        renderer_.set_view(view.camera, view.zoom, view.wide_pixels);
        renderer_.set_window(view.window);
        renderer_.set_light(view.light[0], view.light[1], view.light[2]);
        renderer_.set_shading(view.shaded);
        renderer_.set_later_rounding(view.later_rounding);
        if (view.colours)
            renderer_.set_colours(*view.colours);
        target_ = target;
    }

    void draw(const draw_object& object) override {
        if (!object.original || !target_.pixels)
            return;
        renderer_.set_lit(object.lit);
        renderer_.set_plain(object.plain);
        renderer_.draw(target_.indexed(), *object.original, static_cast<std::int16_t>(object.x),
                       static_cast<std::int16_t>(object.y), static_cast<std::int16_t>(object.z),
                       object.orientation, object.animation);
    }

    void end() override { target_ = {}; }

private:
    space3d::object_renderer renderer_;
    paint_target target_{};
};

class original_presentation final : public presentation {
public:
    std::unique_ptr<render::renderer> make_renderer() override {
        return std::make_unique<render::indexed_renderer>();
    }
    int pixels_per_unit(const core::layout_space&) const override { return 1; }
    std::unique_ptr<model_painter> make_painter(const space3d::trig& trig) override {
        return std::make_unique<original_painter>(trig);
    }
};

} // namespace

std::unique_ptr<presentation> make_original_presentation() {
    return std::make_unique<original_presentation>();
}

std::unique_ptr<model_painter> make_painter(presentation* from, const space3d::trig& trig) {
    if (from)
        return from->make_painter(trig);
    return std::make_unique<original_painter>(trig);
}

} // namespace starspeed::games::present
