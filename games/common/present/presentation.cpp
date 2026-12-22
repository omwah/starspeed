#include "games/common/present/presentation.h"

namespace starspeed::games::present {

namespace {

/// A painter that draws nothing: what a screen given no presentation draws its models with.
class no_painter final : public model_painter {
public:
    void begin(const view3d&, paint_target) override {}
    void draw(const draw_object&) override {}
    void end() override {}
};

} // namespace

std::unique_ptr<model_painter> make_painter(presentation* from, const space3d::trig& trig) {
    if (from)
        return from->make_painter(trig);
    return std::make_unique<no_painter>();
}

} // namespace starspeed::games::present
