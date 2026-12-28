#pragma once
// The Encounter view's layout: the ships in a 3D view (the game's own picture of them, a camera
// that orbits, a grid, handles to move and turn) and on flat maps seen from above, the side, the
// front or any angle. It only shows and asks: what the pointer did comes back as a `layout_edit`.

#include "studio/window/layout_bodies.h"
#include "studio/window/layout_math.h"
#include "studio/window/layout_scene.h"

#include <SDL3/SDL.h>
#include <array>
#include <imgui.h>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::studio {

/// A ship as the layout shows it: the player's first (`who` 0), then the encounter's from 1.
struct layout_item {
    std::array<int, 3> place{};
    int heading = 0, pitch = 0; ///< 65536 to a turn
    std::string species, kind, label;
    unsigned ink = 0xFFFFFFFF;
    int size = 300; ///< its radius in units
    bool wrong = false;
};

/// A distance from the middle of the player's ship, drawn round it: a circle on the maps, and on
/// the level of the ship in the 3D view.
struct layout_ring {
    double radius = 0; ///< in units, as flown
    std::string label;
    unsigned ink = 0xFFFFFFFF;
};

/// What the pointer asked for.
struct layout_edit {
    enum class what { none, move, heading, pitch, add, body };
    what kind = what::none;
    std::vector<int> who;       ///< `move`: every chosen ship; else the one
    std::array<int, 3> by{};    ///< `move`: how far; `add`: where
    int value = 0;              ///< `heading`, `pitch`: the new angle (65536 to a turn)
    std::string body;           ///< `body`: which
    std::array<double, 3> to{}; ///< `body`: where to
    std::string pressed;        ///< a sun or world just taken hold of (with any `kind`)
};

class layout_view {
public:
    enum class mode { space, maps, both };
    enum class grip { none, move, raise, heading, pitch, body, orbit, pan, box };
    enum class view_from { above, side, front, seat };

    layout_view(const project& pack, SDL_Renderer* renderer,
                std::shared_ptr<render::gpu_surface> gpu);
    ~layout_view();
    layout_view(const layout_view&) = delete;
    layout_view& operator=(const layout_view&) = delete;

    /// Draws the views in what is left of the window. `chosen` is the ship chosen (0: the
    /// player's; -1: none), which a click changes.
    layout_edit frame(const std::vector<layout_item>& items, const std::string& system,
                      bool editable, int& chosen);
    /// Shows all the ships again, at the next frame.
    void fit();
    /// Drops what is being dragged.
    void cancel();
    /// Loads the game again at the next frame (the pack's files have changed).
    void forget();

    void set_mode(mode m) { mode_ = m; }
    void look(view_from from);
    /// Every ship chosen (the one of `chosen` among them).
    const std::set<int>& chosen_all() const { return picked_; }
    /// Whether the sun and worlds are kept from being dragged (they are, until unlocked).
    bool locked() const { return locked_; }
    void lock(bool locked) { locked_ = locked; }
    /// Keeps the ships where they are: only the sun and worlds are laid out.
    void fix_ships(bool fixed) { ships_fixed_ = fixed; }
    /// Only ships are laid out, round the player's, which stays where it is.
    void fix_player(bool fixed) { player_fixed_ = fixed; }
    /// The distances shown round the player's ship, from the next frame on.
    void set_rings(std::vector<layout_ring> rings) { rings_ = std::move(rings); }
    const std::vector<layout_ring>& rings() const { return rings_; }
    /// Where the picture has the sun and worlds, where that is not where the pack's files put
    /// them; the game is loaded again where this has changed.
    void place_bodies(const games::supply::body_places& places);
    /// Where the sun and worlds come from and where a moved one goes.
    void set_bodies(std::unique_ptr<layout_bodies> source) { source_ = std::move(source); }
    layout_bodies& bodies_source() { return *source_; }

    // ---- for tests -------------------------------------------------------------------------------
    /// Where the pointer takes hold, at the last frame: the ship `who` in the 3D view (`move`) or
    /// its handles, or on the first flat map (`map`); a body by its place among the bodies.
    std::optional<ImVec2> handle(grip what, int who, bool map = false) const;
    const layout::orbit& camera() const { return orbit_; }
    const layout_scene* scene() const { return scene_.get(); }

private:
    struct flat {
        view_from from = view_from::above;
        bool free = false;
        layout::plane plane;
        layout::vec3 middle;
        double scale = 0;
        bool fit = true;
    };
    struct mark {
        grip what;
        int who;
        bool map;
        ImVec2 at;
    };

    void bar();
    void space(ImVec2 size, const std::vector<layout_item>& items, bool editable, int& chosen,
               layout_edit& out);
    void map(int number, ImVec2 size, const std::vector<layout_item>& items, bool editable,
             int& chosen, layout_edit& out);
    /// The items as they are while being dragged.
    std::vector<layout_item> dragged(const std::vector<layout_item>& items) const;
    /// The sun and worlds, the one being dragged where it is dragged to.
    std::vector<layout_body> bodies() const;
    void choose(int who, int& chosen);
    void release(layout_edit& out);
    void fit_space(const std::vector<layout_item>& items);
    void load(const std::string& system);

    const project& pack_;
    SDL_Renderer* renderer_;
    std::shared_ptr<render::gpu_surface> gpu_;
    std::unique_ptr<layout_scene> scene_;
    std::unique_ptr<layout_bodies> source_ = std::make_unique<layout_bodies>();
    std::string scene_trouble_, scene_system_;
    bool tried_ = false;
    SDL_Texture* texture_ = nullptr;
    int texture_w_ = 0, texture_h_ = 0, shown_ = -1;

    std::optional<mode> mode_; ///< none: both where there is room, else the 3D view
    mode now_ = mode::space;
    layout::orbit orbit_;
    bool seat_ = false, fit_space_ = true, locked_ = true, ships_fixed_ = false,
         player_fixed_ = false;
    games::supply::body_places places_;
    std::array<flat, 2> maps_;

    std::vector<layout_ring> rings_;
    std::set<int> picked_;
    int last_chosen_ = -1;

    grip grip_ = grip::none;
    int held_ = -1, pane_ = -1; ///< the ship held, and the pane (-1: the 3D view; 0, 1: a map)
    bool moved_ = false;
    std::array<double, 3> by_{};
    int angle_ = 0;
    layout_body body_;   ///< the body held, as it was
    layout::vec3 from_;  ///< where the drag began, on the level of what is held
    ImVec2 from_screen_;
    std::vector<mark> marks_;
};

} // namespace starspeed::studio
