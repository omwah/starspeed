#include "games/common/opening/space_view.h"

#include <algorithm>
#include <array>

namespace starspeed::games::opening {

namespace {
// The order the original draws the bodies in (what is behind goes first).
constexpr std::array<int, 5> draw_order{space_scene::fifth, space_scene::first, space_scene::second,
                                        space_scene::third, space_scene::fourth};
} // namespace

space_view::space_view(const space3d::trig& trig) : trig_(&trig), renderer_(trig) {
    // A model's colour numbers are palette numbers as they are.
    std::array<std::uint8_t, 256> identity{};
    for (int i = 0; i < 256; ++i)
        identity[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(i);
    renderer_.set_colours(identity);
    renderer_.set_window({0, 0, space_scene::screen_width - 1, space_scene::screen_height - 1,
                          space_scene::centre_x, space_scene::centre_y});
}

void space_view::draw(const space_scene& scene, const formats::model_catalog& models,
                      std::span<std::uint8_t> pixels) {
    constexpr int width = space_scene::screen_width, height = space_scene::screen_height;
    std::fill(pixels.begin(), pixels.begin() + width * height, std::uint8_t{0});
    // The stars: each is a pixel, measured from the middle of the screen.
    for (int i = 0; i < flight::starfield::count; ++i) {
        const auto star = scene.stars.at(i);
        const int x = star.x + space_scene::centre_x, y = star.y + space_scene::centre_y;
        if (x >= 0 && x < width && y >= 0 && y < height)
            pixels[static_cast<std::size_t>(y * width + x)] = static_cast<std::uint8_t>(star.colour);
    }
    const auto neg = [](std::uint16_t v) { return static_cast<std::uint16_t>(0 - v); };
    renderer_.set_view(space3d::rotation_zyx(*trig_, 0, 0, 0), 0x80, false);
    for (const int i : draw_order) {
        const auto& o = scene.objects.objects[static_cast<std::size_t>(i)];
        if (o.state() == 0 || o.damage_taken != 0)
            continue;
        const std::size_t object = o.model & 0x7F;
        if (object >= models.objects.size() || models.objects[object].detail.empty())
            continue;
        const auto animation = scene.animation();
        const auto orientation = space3d::object_orientation(*trig_, neg(o.heading), o.pitch, o.roll);
        renderer_.draw({pixels.data(), width}, models.objects[object], o.x, o.z,
                       static_cast<std::int16_t>(-o.y), orientation, animation);
    }
}

} // namespace starspeed::games::opening
