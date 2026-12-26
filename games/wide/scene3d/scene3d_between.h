#pragma once
// A picture of a 3D scene between two of its ticks, for a maker of videos whose frames do not
// fall on the ticks: the bodies and the camera are drawn part of the way from where they were at
// the tick before to where they are at the last one. A body or a camera put somewhere (not moved
// there), and a cut, are never drawn part of the way. Only a screen told to draws so
// (`screen::draw_between_ticks`): a game being played draws its ticks. For drawing alone: what
// is moved for a picture is put back after it, and the scene is the same with it or without.

#include "games/wide/combat/wide_world.h"

#include <cstdint>
#include <vector>

namespace starspeed::games::scene3d {

class director;

/// What a picture part of the way shows of the camera.
struct seen_from {
    combat::wide::free_eye eye;
    int fov = 60;
};

class between {
public:
    /// Keeps the scene as it is now, before the tick that moves it on.
    void keep(const director& scene);

    /// For as long as it lives, the scene's bodies are `part` 65536ths of the way from where they
    /// were kept to where they are, and `seen` says where the camera is then.
    class picture {
    public:
        picture(const between* from, director& scene, std::int32_t part);
        ~picture();
        picture(const picture&) = delete;
        picture& operator=(const picture&) = delete;
        const seen_from& seen() const { return seen_; }

    private:
        struct moved {
            std::size_t slot = 0;
            combat::wide::vec at;
            combat::wide::mat facing{};
        };
        director* scene_;
        std::vector<moved> back_;
        seen_from seen_;
    };

private:
    struct body {
        std::uint64_t serial = 0;
        combat::wide::vec at;
        combat::wide::mat facing{};
    };
    std::vector<body> bodies_;
    seen_from seen_;
    int camera_ = -1, cockpit_ = -1;
    bool kept_ = false;
};

} // namespace starspeed::games::scene3d
