#pragma once
// The window's Room workspace: the room as the game draws it, with its floor, its things and what
// hides the pilot laid over it, the list of things and the inspector. Every look and every change
// is one of the `room.` commands.

#include "games/wide/room/room_particles.h"

#include <SDL3/SDL.h>
#include <cstdint>
#include <functional>
#include <imgui.h>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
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
    /// Makes a move by the arrow keys, which is held until the keys rest, a change at once: before
    /// the pack is saved, closed or changed otherwise, and before something else is chosen.
    void put_waiting();
    /// The panels of the workspace.
    void frame();
    /// Puts them in the space `space` of size `size`, where no arrangement is kept.
    static void arrange(ImGuiID space, ImVec2 size);
    void play_in_game();
    const std::string& room() const { return room_; }
    /// The emitter chosen (empty: none), and one put where the picture is next clicked.
    const std::string& emitter_chosen() const { return chosen_emitter_; }
    void add_emitter() { adding_emitter_ = true; }
    /// How much nearer than the whole room the picture is, and where the room's (x, y) is drawn.
    float nearer() const { return nearer_; }
    ImVec2 place_of(ImVec2 at) const {
        return {origin_.x + at.x * scale_, origin_.y + at.y * scale_};
    }
    /// Where an emitter's mark was last drawn, or (`way`) the end of its line (none: it was not).
    std::optional<ImVec2> emitter_place(const std::string& id, bool way = false) const;

private:
    using json = nlohmann::ordered_json;
    enum class drag {
        none,
        area,
        size,
        stand,
        place,
        entry,
        floor,
        hides,
        new_box,
        emitter,
        way,
        reach
    };

    void things_panel();
    void picture_panel();
    void inspector_panel();
    /// The keys of the picture: they move, take out and centre what is chosen.
    void picture_keys();
    void put_dragged(int dx, int dy);
    /// Takes the chosen thing, way in or emitter out of the room.
    void take_out();
    void thing_inspector(const json& thing);
    void model_fields(const json& record, bool actor,
                      const std::function<void(const char*, const json&)>& put);
    void camera_fields(const json& set);
    void entry_inspector(const json& entry);
    void emitter_inspector(const json& emitter);
    void room_inspector();
    void emitters_list();
    /// Whether the game draws particles in the room, and it has something that gives them off.
    bool gives_off() const;
    /// The particles where they are at this moment, over the picture.
    void draw_particles(ImVec2 origin, float scale);
    /// An emitter of the kind `effect` (empty: the first there is) at a place of the room.
    void put_emitter(ImVec2 at, const std::string& effect);
    /// Edits `steps` in place; true where they are to be written.
    bool steps_editor(json& steps, const std::string& clicked);
    /// Edits what the steps of words have beside them: who says them or where they stand, and the
    /// box they are in. True where they are to be written.
    bool words_fields(json& step, const std::vector<std::string>& speakers);
    /// Edits the answers of the choice that is step `at` of `steps`.
    bool answers_fields(json& steps, std::size_t at);
    /// What the game's scripts offer the steps (`room.offers`), asked for where a step needs it.
    const json& offers();
    void refresh_picture();
    bool load_picture(const std::string& path);
    /// Runs a command that changes the room, and reads the room again.
    bool change(const std::string& command, const json& args);
    const json* thing(const std::string& id) const;
    const json* entry(const std::string& id) const;
    const json* emitter(const std::string& id) const;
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
    std::string chosen_emitter_; ///< where it is an emitter that is chosen

    SDL_Texture* picture_ = nullptr;
    int picture_w_ = 0, picture_h_ = 0;
    bool stale_ = true, clicked_picture_ = false;
    ImVec2 space_{320, 200};

    bool show_floor_ = true, show_things_ = true, show_hides_ = true, adding_ = false;
    drag drag_ = drag::none;
    std::size_t drag_ring_ = 0, drag_corner_ = 0;
    ImVec2 drag_from_{}, drag_to_{};
    float nearer_ = 1; ///< how much nearer than the whole room
    ImVec2 middle_{};  ///< the room's place in the middle of the panel, where it is nearer
    ImVec2 origin_{};  ///< where the picture was last drawn, and how large a point of it
    float scale_ = 1;
    ImVec2 nudged_{};   ///< how far the arrow keys moved the thing chosen
    float nudging_ = 0; ///< seconds until that is put there (0: the keys move nothing)
    json dragged_;      ///< the record or the shape as it is dragged

    json steps_;    ///< the steps being edited of the thing chosen
    json triggers_; ///< and the room's triggers
    json offers_;   ///< (null: not asked for since the room was read)
    std::string copy_name_;

    // its particles
    bool adding_emitter_ = false, show_particles_ = true;
    int particles_said_ = 0; ///< how many the pack's lighting has, in per cent (0: none are drawn)
    std::string grouped_;    ///< the emitters the groups are of, as text
    std::vector<games::room::emitter_group> groups_;
    double density_ = 1;
    SDL_Texture* marks_ = nullptr; ///< of the room's size
    int marks_w_ = 0, marks_h_ = 0;
    std::int64_t marks_at_ = -1; ///< the tick they were drawn at
    render::rect marks_on_{};
    std::map<std::string, ImVec2> emitter_places_, emitter_ways_;
};

} // namespace starspeed::studio
