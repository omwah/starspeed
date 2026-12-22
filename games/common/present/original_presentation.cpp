#include "games/common/present/original_presentation.h"

#include "games/common/present/original_meshes.h"
#include "games/common/space3d/object_renderer.h"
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

class original_presentation final : public original_games_presentation {
public:
    std::unique_ptr<render::renderer> make_renderer() override {
        if (meshes_)
            return meshes_->make_renderer();
        return std::make_unique<render::indexed_renderer>();
    }
    int pixels_per_unit(const core::layout_space& space) const override {
        return meshes_ ? meshes_->pixels_per_unit(space) : 1;
    }
    std::unique_ptr<model_painter> make_painter(const space3d::trig& trig) override {
        if (meshes_)
            return meshes_->make_painter(trig);
        return std::make_unique<original_painter>(trig);
    }
    bool draws_meshes() const override { return meshes_ && meshes_->draws_meshes(); }
    bool cockpit_over_meshes() const override { return meshes_ && meshes_->cockpit_over_meshes(); }
    void use_gpu(std::shared_ptr<render::gpu_surface> gpu) override {
        if (meshes_)
            meshes_->use_gpu(std::move(gpu));
    }
    bool take_original_meshes(int per_unit) override {
        if (per_unit <= 0)
            return false;
        meshes_ = make_original_mesh_presentation(per_unit);
        meshes_->use_original_meshes(false);
        return true;
    }
    void use_original_meshes(bool on) override {
        if (meshes_)
            meshes_->use_original_meshes(on);
    }

private:
    /// The models drawn by the GPU, where taken.
    std::unique_ptr<original_models_presentation> meshes_;
};

} // namespace

original_games_presentation* as_original(presentation& drawing) {
    return dynamic_cast<original_games_presentation*>(&drawing);
}

std::unique_ptr<presentation> make_original_presentation() {
    return std::make_unique<original_presentation>();
}

std::unique_ptr<model_painter> make_original_painter(const space3d::trig& trig) {
    return std::make_unique<original_painter>(trig);
}

std::unique_ptr<model_painter> make_painter_or_original(presentation* from,
                                                        const space3d::trig& trig) {
    if (from)
        return from->make_painter(trig);
    return make_original_painter(trig);
}

} // namespace starspeed::games::present
