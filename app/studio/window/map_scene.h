#pragma once
// The star map in three dimensions of a pack as the game draws it: the game's own chart, opened at
// a new game on a stage and seen from wherever its viewer likes, with the systems where its viewer
// puts them. For the Systems workspace's map and for `starmap.picture`.

#include "content/content.h"
#include "core/error.h"
#include "engine/render/gpu_surface.h"
#include "games/common/screens/star_map_view.h"
#include "render/renderer.h"
#include "studio/core/project.h"
#include "studio/core/star_map.h"

#include <array>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>

namespace starspeed::studio {

class map_scene {
public:
    /// The map of the cluster `cluster` of the pack as it is (changes held included). `gpu` draws
    /// the pictures (null: software).
    static core::result<std::unique_ptr<map_scene>> open(const project& pack, int cluster,
                                                         std::shared_ptr<render::gpu_surface> gpu);
    ~map_scene();
    map_scene(const map_scene&) = delete;
    map_scene& operator=(const map_scene&) = delete;

    /// How the map is looked at: turned, slid and zoomed here as the player does it in the game.
    games::screens::star_map::motion& eye();

    /// Puts the system that files call `key` (in small letters) at a place of the chart.
    void put(const std::string& key, const std::array<int, 3>& to);
    /// Makes it the one chosen, as a player does.
    void choose(const std::string& key);

    /// The picture of the whole page (null: it could not be drawn). Good until the next call, and
    /// drawn again only where something changed, which `drawn` counts.
    const content::image* picture();
    int drawn() const;

    /// The page's size, and the part of it the map is in, in the page's units.
    std::array<int, 2> page() const;
    render::rect window() const;
    /// The sums of the picture as it is looked at now (its places are from the window's top left).
    games::screens::star_map::view seen() const;
    /// Where a place of the chart is in the map's space, and what the map makes of its heights (1:
    /// as they are).
    games::screens::star_map::vec3 place_of(const std::array<double, 3>& at) const;
    double height_drawn() const;

private:
    struct state;
    explicit map_scene(std::unique_ptr<state> held);
    std::unique_ptr<state> state_;
};

/// Draws the map into the .png file `out`, in software (`studio_session::draw_star_map`).
core::result<void> draw_star_map(const project& pack, const star_map_shot& shot,
                                 const std::filesystem::path& out);

/// The bytes of a .png file with the model `what` (`bodies:harbour_sun`) as a small round picture
/// with nothing about it (`studio_session::draw_sun`).
core::result<std::string> draw_sun(const project& pack, const std::string& what);

} // namespace starspeed::studio
