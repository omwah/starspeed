#pragma once
// What the Systems workspace's star map in three dimensions keeps (system_map.cpp): the game's own
// map (map_scene.h), how it is looked at, which systems are chosen, and what the pointer holds.

#include "studio/core/system_journeys.h"
#include "studio/window/map_scene.h"

#include <SDL3/SDL.h>
#include <array>
#include <imgui.h>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::studio {

struct system_map {
    using vec3 = games::orbit_view::vec3;
    enum class hold { none, press, level, height, turn, slide, choose };

    explicit system_map(SDL_Renderer* with) : renderer(with) {}
    ~system_map() { SDL_DestroyTexture(texture); }
    system_map(const system_map&) = delete;
    system_map& operator=(const system_map&) = delete;

    SDL_Renderer* renderer;
    SDL_Texture* texture = nullptr;
    int texture_w = 0, texture_h = 0, uploaded = -1;

    bool seen = false; ///< the panel is what the middle shows
    std::unique_ptr<map_scene> scene;
    std::string made_from; ///< what of the pack the scene was made from
    std::string trouble;   ///< why there is none
    std::optional<games::screens::star_map::camera> first; ///< how the game opens it

    // what is known of the pack as it was last read
    int read = -1;
    std::optional<journey_sums> sums;
    nlohmann::ordered_json look;           ///< the answer of `starmap.show`
    std::map<int, std::vector<int>> rings; ///< by cluster, the farthest place 1, 2, ... legs away
    std::vector<std::string> pictures;     ///< the pack's, as the look file names them

    // what is chosen: `from` is measured from; the systems picked move together
    std::size_t last = 0;
    std::optional<std::size_t> from;
    std::set<std::size_t> picked;

    bool show_rings = true;
    hold held = hold::none;
    bool with_shift = false;
    std::optional<std::size_t> under; ///< the system the button went down on
    ImVec2 pressed_at{};
    vec3 grabbed;              ///< the place of the level under the pointer as it was taken hold of
    double up_a_unit = 1;      ///< how many points of the screen a unit up takes there
    std::array<int, 3> by{};   ///< how far the picked ones are moved, before it is a change
    double nudged = 0;         ///< seconds until what the arrow keys moved is put there
    bool nearly_level = false; ///< a drag was tried that the view is too level for
    int typing = 0, typed = 0; ///< the field typed in (0: none) and what it holds

    // for tests: where each system and the arrow for the height were last drawn
    std::map<std::size_t, ImVec2> places;
    std::optional<ImVec2> arrow;
    std::array<ImVec2, 2> fields{}; ///< the middles of the distance and of the legs
    std::array<ImVec2, 2> area{};

    int cluster = 0;                      ///< whose map the scene is of
    games::screens::star_map::camera eye; ///< how it is looked at, kept when it is made anew
    double ticks = 0;                     ///< parts of a tick of the game gone by

    bool moving() const { return by != std::array<int, 3>{}; }
};

} // namespace starspeed::studio
