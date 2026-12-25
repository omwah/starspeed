#pragma once
// The window's Room workspace: the room as the game draws it, with its floor, its things and what
// hides the pilot laid over it, the list of things and the inspector. Every look and every change
// is one of the `room.` commands.

#include <SDL3/SDL.h>
#include <imgui.h>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace starspeed::studio {

class app;
struct studio_session;

class room_view {
public:
    room_view(app& owner, studio_session& on, SDL_Renderer* renderer);
    ~room_view();
    room_view(const room_view&) = delete;
    room_view& operator=(const room_view&) = delete;

    /// Opens the room `name` (empty: the one open, else the pack's first).
    void open(const std::string& name);
    void select(const std::string& id);
    /// Reads the room again (the pack has changed).
    void read();
    /// The panels of the workspace.
    void frame();
    /// Puts them in the space `space` of size `size`, where no arrangement is kept.
    static void arrange(ImGuiID space, ImVec2 size);
    void play_in_game();
    const std::string& room() const { return room_; }

private:
    using json = nlohmann::ordered_json;
    enum class drag { none, area, size, stand, place, entry, floor, hides, new_box };

    void things_panel();
    void picture_panel();
    void inspector_panel();
    void thing_inspector(const json& thing);
    void entry_inspector(const json& entry);
    void room_inspector();
    /// Edits `steps` in place; true where they are to be written.
    bool steps_editor(json& steps, const std::string& clicked);
    void refresh_picture();
    bool load_picture(const std::string& path);
    /// Runs a command that changes the room, and reads the room again.
    bool change(const std::string& command, const json& args);
    const json* thing(const std::string& id) const;
    const json* entry(const std::string& id) const;
    /// Whether the thing's record may be changed (its place is the set's or the script's).
    bool movable(const json& thing) const;
    std::vector<std::string> ids() const;

    app& owner_;
    studio_session& on_;
    SDL_Renderer* renderer_;

    std::vector<std::string> rooms_, sprites_;
    std::string room_, trouble_;
    json info_;
    std::string chosen_;
    bool chosen_entry_ = false;

    SDL_Texture* picture_ = nullptr;
    int picture_w_ = 0, picture_h_ = 0;
    bool stale_ = true, clicked_picture_ = false;
    ImVec2 space_{320, 200};

    bool show_floor_ = true, show_things_ = true, show_hides_ = true, adding_ = false;
    drag drag_ = drag::none;
    std::size_t drag_ring_ = 0, drag_corner_ = 0;
    ImVec2 drag_from_{}, drag_to_{};
    json dragged_; ///< the record or the shape as it is dragged

    json steps_;    ///< the steps being edited of the thing chosen
    json triggers_; ///< and the room's triggers
    std::string copy_name_;
};

} // namespace starspeed::studio
