#pragma once
// The window's Encounter workspace: a map of where the player's ship and each enemy ship stand,
// from above and from the side, the wheelhouse as the game draws it, the inspector, and whether
// the encounter would happen. Every look and every change is one of the `encounter.` commands.

#include <SDL3/SDL.h>
#include <array>
#include <imgui.h>
#include <map>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace starspeed::studio {

class app;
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
    /// Reads the encounter again (the pack has changed).
    void read();
    /// The panels of the workspace.
    void frame();
    /// Puts them in the space `space` of size `size`, where no arrangement is kept.
    static void arrange(ImGuiID space, ImVec2 size);
    /// Starts the game on the encounter.
    void try_it();
    const std::string& encounter() const { return name_; }

private:
    using json = nlohmann::ordered_json;
    static constexpr int the_encounter = -1, the_player = 0; ///< else a ship's number
    enum class drag { none, move, turn, pan };

    void list_panel();
    void link_panel();
    void map_panel();
    /// One view of the map: from above (`side` false) or from the side.
    void map(bool side, ImVec2 size);
    void picture_panel();
    void happens_panel();
    void inspector_panel();
    void encounter_inspector();
    void player_inspector();
    void ship_inspector(std::size_t index);
    void add_ship(int x, int y);
    void fit();
    bool change(const std::string& command, json args);
    /// `encounter.set` of one member; null takes it away.
    void set(const char* key, json value);
    void set_player(const char* key, json value);
    /// Where stand `who` (the player or a ship) is, as it is shown.
    std::array<int, 3> place_of(int who) const;
    long long size_of(const json& ship) const;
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

    // the map's view: the world's place at its middle, and pixels to a unit
    std::array<float, 3> middle_{};
    float scale_ = 0;
    bool fit_ = true; ///< show everything, until the map is moved by hand
    drag drag_ = drag::none;
    bool drag_side_ = false;
    std::array<int, 3> drag_at_{};
    std::array<float, 2> drag_off_{};
    int drag_heading_ = 0;
    std::array<int, 3> menu_at_{};

    SDL_Texture* picture_ = nullptr;
    int picture_w_ = 0, picture_h_ = 0;
    bool draw_picture_ = true, picture_old_ = false;

    std::map<std::string, int> tried_; ///< the variables' values "Will it happen?" is asked with
    int seen_ = 0;
    std::string new_name_, copy_name_, variable_;
    json edited_; ///< the field being edited, until it is let go
};

} // namespace starspeed::studio
