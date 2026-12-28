#include "studio/window/layout_draw.h"

#include "studio/window/strings.h"
#include "studio/window/theme.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace starspeed::studio::drawn {

using layout::vec3;

vec3 at_of(const layout_item& one) {
    return {static_cast<double>(one.place[0]), static_cast<double>(one.place[1]),
            static_cast<double>(one.place[2])};
}

vec3 at_of(const layout_body& one) {
    return {one.at[0], one.at[1], one.at[2]};
}

bool in_reach(const layout::vec3& at) {
    return std::abs(at.x) <= farthest_look && std::abs(at.y) <= farthest_look &&
           std::abs(at.z) <= farthest_look;
}

double part_in_reach(const layout::vec3& at, const layout::vec3& by) {
    double part = 1;
    for (const auto& [from, way] :
         {std::pair{at.x, by.x}, std::pair{at.y, by.y}, std::pair{at.z, by.z}})
        if (std::abs(from + way) > farthest_look && way != 0)
            part = std::min(part, std::max(0.0, (std::copysign(farthest_look, way) - from) / way));
    return part;
}

void keep_in_reach(layout::orbit& eye) {
    if (in_reach(eye.eye()))
        return;
    if (in_reach(eye.target)) {
        eye.distance *= part_in_reach(eye.target, eye.forward() * -eye.distance);
        return;
    }
    const auto held = [](double v) { return std::clamp<double>(v, -farthest_look, farthest_look); };
    const auto at = eye.eye();
    eye.target = layout::vec3{held(at.x), held(at.y), held(at.z)} + eye.forward() * eye.distance;
}

double degrees(int angle) {
    return static_cast<std::int16_t>(angle & (turn - 1)) * 360.0 / turn;
}

int snapped(double deg) {
    const int out = static_cast<int>(std::lround(deg / 5)) * 5;
    return static_cast<int>(std::lround(((out % 360) + 360) % 360 * (turn / 360.0)));
}

double tens(double v) {
    return std::round(v / 10) * 10;
}

std::string whole(double v) {
    char out[32];
    std::snprintf(out, sizeof out, "%.0f", v);
    return out;
}

std::string distance_words(double v) {
    const auto short_of = [](double n) {
        char out[32];
        std::snprintf(out, sizeof out, n < 100 ? "%.1f" : "%.0f", n);
        return std::string(out);
    };
    if (v >= 1e9)
        return tr("layout.thousand_millions", {short_of(v / 1e9)});
    if (v >= 1e6)
        return tr("layout.millions", {short_of(v / 1e6)});
    return whole(v);
}

double round_step(double about) {
    double step = 500;
    while (step < about)
        step *= 2;
    return step;
}

void words(ImDrawList* d, ImVec2 at, ImU32 ink, const std::string& text, float wrap) {
    d->AddText(nullptr, 0, ImVec2(at.x + 1, at.y + 1), colour::back, text.c_str(), nullptr, wrap);
    d->AddText(nullptr, 0, at, ink, text.c_str(), nullptr, wrap);
}

void words_clear(ImDrawList* d, ImVec2 at, ImU32 ink, const std::string& text, const ImRect& room,
                 std::vector<ImRect>& taken, const ImVec2* own, const std::vector<ImVec2>& others) {
    const ImVec2 size = ImGui::CalcTextSize(text.c_str());
    const auto held = [&](ImVec2 p) {
        return ImVec2(std::max(std::min(p.x, room.Max.x - size.x), room.Min.x),
                      std::max(std::min(p.y, room.Max.y - size.y), room.Min.y));
    };
    const auto box = [&](ImVec2 p) {
        return ImRect(p.x - px(3), p.y, p.x + size.x + px(3), p.y + size.y);
    };
    const auto seems_of_another = [&](const ImRect& r) {
        const ImVec2 c = r.GetCenter();
        const auto away = [&](ImVec2 p) { return std::hypot(p.x - c.x, p.y - c.y); };
        return own && std::ranges::any_of(others, [&](ImVec2 p) { return away(p) < away(*own); });
    };
    ImVec2 best = held(at);
    float least = 1e30f;
    const float line = size.y / 2;
    for (int down = -40; down <= 40; ++down)
        for (const float across :
             {0.0f, -size.x / 4, size.x / 4, -size.x / 2, size.x / 2, -size.x - px(30),
              -size.x - px(21), -size.x - px(60), -size.x - px(80), -size.x - px(100)}) {
            const ImVec2 p = held(ImVec2(at.x + across, at.y + static_cast<float>(down) * line));
            const float far = std::hypot((p.x - at.x) / 2, p.y - at.y) +
                              (seems_of_another(box(p)) ? px(1000) : 0.0f);
            if (far < least &&
                std::ranges::none_of(taken, [&](const ImRect& r) { return r.Overlaps(box(p)); }))
                best = p, least = far;
        }
    taken.push_back(box(best));
    words(d, best, ink, text);
}

bool near_to(ImVec2 a, ImVec2 b, float within) {
    return std::hypot(a.x - b.x, a.y - b.y) <= within;
}

std::string body_words(const std::string& id) {
    return tr(id == "sys.sun"     ? "layout.sun"
              : id == "sys.world" ? "layout.world"
                                  : "layout.second");
}

ImU32 body_ink(const std::string& id) {
    return id == "sys.sun" ? colour::amber : colour::words;
}

void arrow_head(ImDrawList* d, ImVec2 at, float dx, float dy, ImU32 ink) {
    const float length = std::max(std::hypot(dx, dy), 1e-3f);
    const ImVec2 u(dx / length, dy / length);
    d->AddTriangleFilled(ImVec2(at.x + u.x * px(9), at.y + u.y * px(9)),
                         ImVec2(at.x - u.y * px(6), at.y + u.x * px(6)),
                         ImVec2(at.x + u.y * px(6), at.y - u.x * px(6)), ink);
}

void picture(ImDrawList* d, ImTextureID texture, ImVec2 at, ImVec2 end) {
    constexpr int tiles = 8;
    const auto corner = [&](int x, int y) {
        return ImVec2(at.x + (end.x - at.x) * static_cast<float>(x) / tiles,
                      at.y + (end.y - at.y) * static_cast<float>(y) / tiles);
    };
    const auto share = [](int n) { return static_cast<float>(n) / tiles; };
    for (int y = 0; y < tiles; ++y)
        for (int x = 0; x < tiles; ++x)
            d->AddImage(texture, corner(x, y), corner(x + 1, y + 1), ImVec2(share(x), share(y)),
                        ImVec2(share(x + 1), share(y + 1)));
}

} // namespace starspeed::studio::drawn
