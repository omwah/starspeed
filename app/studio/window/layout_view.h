#pragma once
// Where the ships of an encounter stand, looked at and changed. The composed view is what the
// player will see: from behind their ship, from its cockpit, or from anywhere; ships are only
// chosen in it. The editing boxes beside it show the same ships in a 3D grid or flat, from above,
// the side, the front, or facing the way the composed view looks; ships are moved and turned there.
// They only show and ask: what the pointer and the keys did comes back as a `layout_edit`.

#include "studio/window/layout_bodies.h"
#include "studio/window/layout_math.h"
#include "studio/window/layout_scene.h"

#include <SDL3/SDL.h>
#include <array>
#include <filesystem>
#include <imgui.h>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

struct ImRect;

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
/// the level of the ship in the 3D grid.
struct layout_ring {
    double radius = 0; ///< in units, as flown
    std::string label;
    unsigned ink = 0xFFFFFFFF;
};

/// What the pointer or a key asked for.
struct layout_edit {
    enum class what { none, move, heading, pitch, add, remove, body };
    what kind = what::none;
    std::vector<int> who;       ///< `move`, `remove`: every ship meant; else the one
    std::array<int, 3> by{};    ///< `move`: how far; `add`: where
    int value = 0;              ///< `heading`, `pitch`: the new angle (65536 to a turn)
    std::string body;           ///< `body`: which
    std::array<double, 3> to{}; ///< `body`: where to
    std::string pressed;        ///< a sun or world just clicked (with any `kind`)
};

class layout_view {
public:
    /// What an editing box shows, in the order of its list.
    enum class box { grid, above, side, front, composed };
    /// Where the composed view looks from.
    enum class from { behind, cockpit, free };
    enum class grip { none, press, move, raise, heading, pitch, body, slide, turn, choose, ball };
    /// The boxes and the composed view, as `handle` counts them.
    static constexpr int top_box = 0, bottom_box = 1, composed_view = 2;

    layout_view(const project& pack, SDL_Renderer* renderer,
                std::shared_ptr<render::gpu_surface> gpu);
    ~layout_view();
    layout_view(const layout_view&) = delete;
    layout_view& operator=(const layout_view&) = delete;

    // ---- one frame
    // -------------------------------------------------------------------------------
    /// Takes what is shown this frame. `chosen` is the ship chosen (0: the player's; -1: none),
    /// which a click and the keys change until `end`.
    void begin(const std::vector<layout_item>& items, const std::string& system, bool editable,
               int& chosen);
    /// The composed view and the editing boxes, each in what is left of the window it is drawn in.
    void composed();
    void boxes();
    /// Takes the keys, and gives what was asked for.
    layout_edit end();
    /// All of these in what is left of one window: beside each other, or where it is narrow under
    /// tabs.
    layout_edit frame(const std::vector<layout_item>& items, const std::string& system,
                      bool editable, int& chosen);

    /// Shows all the ships again in the editing boxes, at the next frame.
    void fit();
    /// And in the composed view: back behind the ship, and the free view as it comes.
    void fit_composed();
    /// What the arrow keys have moved and is not given yet, as one move (`none`: nothing), for what
    /// must come after it.
    layout_edit take_nudged();
    /// Drops what is being dragged or moved by the keys.
    void cancel();
    /// Loads the game again at the next frame (the pack's files have changed).
    void forget();

    // ---- what it shows
    // ---------------------------------------------------------------------------
    void show(int number, box kind);
    box shows(int number) const { return boxes_[static_cast<std::size_t>(number)].kind; }
    void look(from where);
    from looking() const { return from_; }
    /// The free view from `eye` towards `aim`.
    void look_freely(const layout::vec3& eye, const layout::vec3& aim);
    /// Keeps which of the three the composed view was last on in the folder `dir`, and takes up the
    /// one kept there.
    void remember_in(const std::filesystem::path& dir);
    /// The ship pointed at elsewhere (in a list), for the next frame.
    void point_at(int who) { pointing_ = who; }
    /// Centres the editing boxes on the ship `who`.
    void centre_on(int who);
    /// Every ship chosen (the one of `chosen` among them).
    const std::set<int>& chosen_all() const { return picked_; }
    /// Whether the sun and worlds are kept from being dragged (they are, until unlocked).
    bool locked() const { return locked_; }
    void lock(bool locked) { locked_ = locked; }
    /// Keeps the ships where they are: only the sun and worlds are laid out.
    void fix_ships(bool fixed) { ships_fixed_ = fixed; }
    /// Only ships are laid out, round the player's, which stays where it is: no composed view.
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

    // ---- the game's own picture
    // --------------------------------------------------------------------
    /// The picture the game makes when it is played, shown in the composed view's place while it is
    /// asked for with the button there. Without one given, there is no button.
    struct still {
        SDL_Texture* picture = nullptr; ///< (null: there is none, and `trouble` says why)
        int width = 0, height = 0;
        bool old = false; ///< the encounter has changed since
        std::string trouble;
    };
    void show_still(const still& one) { still_ = one, still_offered_ = true; }
    bool still_asked() const { return still_asked_; }
    void ask_still(bool on) { still_asked_ = on; }
    /// Whether it is to be drawn again; asking answers once.
    bool still_again() { return std::exchange(still_again_, false); }

    // ---- for tests and commands
    // --------------------------------------------------------------------
    /// Where the pointer takes hold, at the last frame: the ship `who` (`move`) or its handles in
    /// the box `number`; a body by its place among the bodies.
    std::optional<ImVec2> handle(grip what, int who, int number = top_box) const;
    /// The 3D grid's camera of the box `number`.
    const layout::orbit& camera(int number = top_box) const {
        return boxes_[static_cast<std::size_t>(number)].eye;
    }
    /// What the composed view is seen from, with the ships as they were given last.
    const layout::sight& sight() const { return sight_; }
    const std::vector<layout_body>& worlds() const { return worlds_; }
    layout_scene* scene() const { return scene_.get(); }
    /// Why the game could not be loaded (empty: it is).
    const std::string& trouble() const { return scene_trouble_; }
    /// The composed view's picture as the game draws it, with nothing over it (null: there is
    /// none), of what `begin` was given.
    const content::image* composed_picture();
    /// The editing box `number` alone, without its list, in `size` of the window.
    void draw_box(int number, ImVec2 size);
    /// Pictures that take longer than this, in milliseconds, are drawn less often while something
    /// is dragged.
    void slow_from(double milliseconds) { slow_ = milliseconds; }
    /// Looks from the player's ship ahead, in the 3D grid of the box `number`.
    void look_from_seat(int number);
    /// How many editing boxes the last frame had.
    int boxes_shown() const { return boxes_shown_; }

private:
    /// An editing box: what it shows and from where.
    struct shown_box {
        box kind = box::grid;
        layout::orbit eye;       ///< the 3D grid's
        layout::vec3 middle;     ///< a flat one's
        double scale = 0;        ///< points a unit takes
        bool fit = true;         ///< all is to be shown
        bool everything = false; ///< with the sun and worlds
        bool seat = false;       ///< seen from the player's ship, until it is looked about
        // what its picture was last drawn from, when, and how long that took
        layout::orbit drawn_eye;
        std::vector<layout_item> drawn_items;
        double drawn_at = -1, took = 0;
    };
    /// How a box shows the world this frame (layout_boxes.cpp).
    struct pane;
    struct mark {
        grip what;
        int who, number;
        ImVec2 at;
    };
    struct kept_picture {
        SDL_Texture* texture = nullptr;
        int width = 0, height = 0, drawn = -1;
    };

    bool holds_back(double took, double at) const;
    bool with_composed() const { return !player_fixed_; }
    bool can_edit() const { return editable_ && !ships_fixed_; }
    bool can_move(int who) const { return can_edit() && !(player_fixed_ && who == 0); }
    void load(const std::string& system);
    /// The items as they are while being dragged.
    std::vector<layout_item> dragged() const;
    std::vector<layout_body> bodies() const;
    layout::sight sight_of(const layout_item& own) const;
    void turn_composed(double yaw, double down);
    void look_from_end(const layout::vec3& way);
    void home(bool in_composed);

    void click(int who, bool add);
    void choose_none();
    /// Gives the moves made by the keys, as one; true where there are any.
    bool put_nudged();
    void release();
    void keys();

    // layout_boxes.cpp
    void bar();
    void one_box(int number, ImVec2 size);
    layout::plane plane_of(const shown_box& b) const;
    pane pane_of(int number, ImVec2 at, ImVec2 size);
    void fit_box(int number, ImVec2 size);
    void draw_grid(const pane& p, ImDrawList* d, std::vector<ImRect>& taken);
    void draw_camera(const pane& p, ImDrawList* d, std::vector<ImRect>& taken);
    void draw_handles(const pane& p, ImDrawList* d, std::vector<ImRect>& taken);
    void take_pointer(pane& p, bool hovered, bool activated, bool let_go);
    void drag(pane& p);
    /// Whether the handle `what` of `one` can be seen and used in `p`.
    bool has_handle(const pane& p, grip what, const layout_item& one) const;
    double ring_of(const pane& p, const layout_item& one) const;

    // layout_composed.cpp
    void composed_bar();
    layout_shot composed_shot() const;
    void composed_pointer(bool hovered, bool activated, bool let_go, ImVec2 ball, bool balled);
    std::string outside_words() const;
    /// The picture as the renderer has it (null: there is none).
    SDL_Texture* put_picture(const content::image* picture, int view);

    const project& pack_;
    SDL_Renderer* renderer_;
    std::shared_ptr<render::gpu_surface> gpu_;
    std::unique_ptr<layout_scene> scene_;
    std::unique_ptr<layout_bodies> source_ = std::make_unique<layout_bodies>();
    std::string scene_trouble_, scene_system_;
    bool tried_ = false;
    std::array<kept_picture, 3> pictures_;
    games::supply::body_places places_;

    // this frame
    std::vector<layout_item> items_, now_; ///< as given, and as they are while being dragged
    std::vector<layout_body> worlds_;
    layout::sight sight_, plane_sight_; ///< the composed view's; the same with nothing dragged
    int* chosen_ = nullptr;
    int nobody_ = -1;
    bool editable_ = false;
    layout_edit out_;
    std::vector<mark> marks_;
    int pointed_ = -1, pointing_ = -1; ///< the ship pointed at: this frame's, and the next's
    int over_ = -1;                    ///< the view the pointer is over (as `handle` counts)
    int used_ = -1;                    ///< and the one last clicked (-1: something else was)
    bool drawn_composed_ = false;

    // what is shown
    std::array<shown_box, 2> boxes_;
    int boxes_shown_ = 0;
    from from_ = from::behind;
    double turn_ = 0, tip_ = 0, zoom_ = 1; ///< how the view from behind is turned and how near
    layout::orbit free_;
    bool free_set_ = false, free_fit_ = false;
    std::filesystem::path kept_in_;
    bool locked_ = true, ships_fixed_ = false, player_fixed_ = false;
    std::vector<layout_ring> rings_;
    still still_;
    bool still_offered_ = false, still_asked_ = false, still_again_ = false;
    /// The composed picture as it is shown, which while something is dragged on a slow machine is
    /// a little behind.
    std::vector<layout_item> composed_items_;
    layout::sight composed_sight_;
    double composed_at_ = -1, composed_took_ = 0;
    double slow_ = 30;

    std::set<int> picked_;
    int last_chosen_ = -1, chosen_before_ = -1;

    // what is dragged
    grip grip_ = grip::none;
    int held_ = -1, pane_ = -1; ///< the ship held, and the view it is held in
    bool moved_ = false, held_add_ = false, held_picked_ = false;
    std::array<double, 3> by_{};
    int angle_ = 0;
    layout_body body_; ///< the body held, as it was
    ImVec2 from_screen_;

    std::array<int, 3> nudged_{}; ///< moved by the keys and not yet given
    double nudge_left_ = 0;
};

/// The words of the commands for what a box shows and where the composed view looks from:
/// grid, above, side, front, composed_edit (of a fleet: any angle); behind, cockpit, free.
std::optional<layout_view::box> box_called(std::string_view word);
std::optional<layout_view::from> look_called(std::string_view word);

} // namespace starspeed::studio
