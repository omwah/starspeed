#pragma once
// The window's Encounter workspace: where the player's ship and each enemy ship stand, in a 3D
// view and on flat maps (layout_view.h), the wheelhouse as the game draws it, the inspector, and whether
// the encounter would happen. Every look and every change is one of the `encounter.` commands.

#include <SDL3/SDL.h>
#include <array>
#include <imgui.h>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace starspeed::studio {

class app;
class body_panel;
class layout_view;
struct studio_session;

class encounter_view {
public:
    encounter_view(app& owner, studio_session& on, SDL_Renderer* renderer);
    ~encounter_view();
    encounter_view(const encounter_view&) = delete;
    encounter_view& operator=(const encounter_view&) = delete;

    /// Opens the encounter `name` (empty: the one open, else the pack's first).
    void open(const std::string& name);
    /// Chooses `player` or `ship:<number>` (from 1); anything else chooses the encounter itself.
    void select(const std::string& what);
    /// The sun and worlds, as the encounter has them.
    body_panel& bodies() { return *bodies_; }
    /// Reads the encounter again (the pack has changed).
    void read();
    /// The panels of the workspace.
    void frame();
    /// Puts them in the space `space` of size `size`, where no arrangement is kept.
    static void arrange(ImGuiID space, ImVec2 size);
    /// Starts the game on the encounter.
    void try_it();
    const std::string& encounter() const { return name_; }
    /// The ships' layout views (for the tests, which drive them).
    layout_view& layout() { return *layout_; }
    /// The ship chosen (0: the player's; -1: the encounter itself).
    int chosen() const { return chosen_; }
    /// Has the layout load the game again (the pack's files have changed).
    void forget_layout();

private:
    using json = nlohmann::ordered_json;
    static constexpr int the_encounter = -1, the_player = 0; ///< else a ship's number

    void list_panel();
    void link_panel();
    /// The layout views (layout_panel.cpp).
    void map_panel();
    void picture_panel();
    void happens_panel();
    void inspector_panel();
    void encounter_inspector();
    void player_inspector();
    void ship_inspector(std::size_t index);
    void add_ship(int x, int y);
    bool change(const std::string& command, json args);
    /// `encounter.set` of one member; null takes it away.
    void set(const char* key, json value);
    void set_player(const char* key, json value);
    /// Where stand `who` (the player or a ship) is, as it is shown.
    std::array<int, 3> place_of(int who) const;
    long long size_of(const json& ship) const;
    ImU32 species_ink(const std::string& name) const;
    std::size_t ships() const;
    bool wrong(int who) const;
    void ask_why();

    app& owner_;
    studio_session& on_;
    SDL_Renderer* renderer_;

    std::vector<std::string> names_;
    std::string name_, trouble_;
    json options_, info_, doc_, why_;
    int chosen_ = the_encounter;
    bool editable_ = false;

    std::unique_ptr<layout_view> layout_;
    std::unique_ptr<body_panel> bodies_;

    SDL_Texture* picture_ = nullptr;
    int picture_w_ = 0, picture_h_ = 0;
    bool draw_picture_ = true, picture_old_ = false;

    std::map<std::string, int> tried_; ///< the variables' values "Will it happen?" is asked with
    int seen_ = 0;
    std::string new_name_, copy_name_, variable_;
    json edited_; ///< the field being edited, until it is let go
};

} // namespace starspeed::studio
