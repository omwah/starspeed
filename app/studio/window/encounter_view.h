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
class encounter_view;
class layout_bodies;
class layout_view;
struct studio_session;

/// The sun and worlds of what `view` shows, from the `body.` commands, for its layout views.
std::unique_ptr<layout_bodies> listed_bodies(encounter_view& view);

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
    /// Shows the sun and worlds of the star system `system` as the pack lays them out.
    void open_system(const std::string& system);
    /// The star system laid out (empty: an encounter is shown).
    const std::string& system() const { return system_; }
    /// Chooses the sun or a world by its id (empty: none), for the inspector's fields.
    void select_body(const std::string& id) { body_ = id; }
    /// Puts the body `id` at `to` for what is shown; false with `why` where it cannot be.
    bool move_body(const std::string& id, const std::array<double, 3>& to, std::string& why);
    /// What `body.list` says of what is shown (null: it gave nothing).
    const nlohmann::ordered_json& body_list() const { return bodies_; }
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
    void read_bodies();
    /// What `body.` commands are about: the system laid out, else the encounter.
    json body_subject() const;
    bool bodies_editable() const;
    /// The sun and worlds in the inspector's list, and the fields of the one chosen.
    void body_rows();
    void body_inspector();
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

    std::string system_, body_; ///< the system laid out; the sun or world chosen
    json bodies_;               ///< what `body.list` says
    json body_edit_;            ///< a field of the chosen body being typed in

    std::unique_ptr<layout_view> layout_;

    SDL_Texture* picture_ = nullptr;
    int picture_w_ = 0, picture_h_ = 0;
    bool draw_picture_ = true, picture_old_ = false;

    std::map<std::string, int> tried_; ///< the variables' values "Will it happen?" is asked with
    int seen_ = 0;
    std::string new_name_, copy_name_, variable_;
    json edited_; ///< the field being edited, until it is let go
};

} // namespace starspeed::studio
