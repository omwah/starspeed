#pragma once
// The browser: everything the pack has, the same panel in every workspace, with small pictures,
// search and stars. A click shows a resource in the Inspector, with its preview; a double click
// opens the workspace that edits it; dragged, it goes where it is let go. A field that wants a
// resource has it chosen here too.

#include "engine/render/gpu_surface.h"
#include "games/common/animation/sprite.h"
#include "studio/core/commands.h"
#include "studio/core/resources.h"
#include "studio/window/resource_picture.h"
#include "studio/window/sound_player.h"

#include <SDL3/SDL.h>
#include <chrono>
#include <functional>
#include <imgui.h>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::studio {

class app;
enum class workspace;

/// What a resource dragged is to Dear ImGui: its payload is the resource's id.
inline constexpr const char* resource_payload = "resource";

/// Whether `name` has `find` in it, large and small letters alike.
bool matches(const std::string& name, const std::string& find);

/// The colour of a kind of resource.
ImU32 resource_colour(const std::string& kind);

class resource_panel {
public:
    resource_panel(app& owner, studio_session& on, SDL_Renderer* renderer,
                   std::shared_ptr<render::gpu_surface> gpu, bool shown);
    ~resource_panel();
    resource_panel(const resource_panel&) = delete;
    resource_panel& operator=(const resource_panel&) = delete;

    /// The pack may be another: all of it is read again.
    void read();

    /// The browser as a window of the workspace shown.
    void browser();
    /// The browser's window in the workspace `which`.
    static std::string window_name(workspace which, bool narrow = false);
    /// Puts it in the dock node `left`, above the workspace's own list `list` (a panel's name).
    static void dock(ImGuiID left, workspace which, const char* list);

    /// Whether a resource is shown in the Inspector, in place of what the workspace has there.
    bool inspecting() const { return !chosen_.empty(); }
    const std::string& chosen() const { return chosen_; }
    /// Draws it, in the window begun.
    void inspector();
    /// Shows a resource (one click), or opens it where it is edited (two).
    void choose(const std::string& id);
    void open(const std::string& id);
    /// Shows it when the next frame begins (for a button of a panel being drawn).
    void ask_for(const std::string& id) { choose_next_ = id; }
    /// Shows none.
    void forget();
    /// At the start of a frame: does what a click of the last one asked for.
    void act();
    /// At the end of a frame: a click in another panel shows what that panel has again.
    void end_frame(float top);

    /// Has a resource of the kinds `kinds` chosen for `what` (`now`: the one it has), for as long
    /// as `still` says that what it is for is there and shown.
    void pick(std::string what, std::vector<std::string> kinds, std::string now,
              std::function<void(const resource&)> take, std::function<bool()> still);
    void drop_pick();
    bool picking() const { return static_cast<bool>(take_); }

    /// The resource being dragged (null: none).
    const resource* dragged() const;
    const resource* find(const std::string& id) const { return list_.find(id); }
    /// Takes a resource of the kind `kind` let go on the thing last drawn.
    std::optional<resource> dropped_here(const std::string& kind);

    /// Every small picture is drawn at once (for a picture of the window).
    void draw_at_once() { at_once_ = true; }
    bool draws_at_once() const { return at_once_; }
    /// Whether the window is on show, and so has its sounds heard.
    bool on_show() const { return heard_; }
    /// Whether the resources are shown as large pictures, and not as a list.
    bool large_pictures() const { return pictures_; }
    /// Where the row or picture of a resource was last drawn (none: it is not in sight).
    std::optional<ImVec2> place_of(const std::string& id) const;
    /// How long the sound shown is, in seconds (0: none is ready).
    double sound_seconds() const;
    /// Why the resource shown cannot be (empty: it can, or it is still made ready).
    const std::string& trouble() const;

private:
    struct held_picture {
        SDL_Texture* held = nullptr;
        int width = 0, height = 0;
    };
    struct small_picture {
        held_picture now;
        std::string key;    ///< what it was made from
        std::string wanted; ///< what it is to be made from (empty: not looked up yet)
        bool tried = false; ///< it is of the pack as it is
    };

    bool in_tab(const resource& one);
    const std::map<std::string, std::vector<std::string>>& uses();
    std::string shown_here() const;
    void item(const resource& one, float cell);
    void menu(const resource& one);
    void sign(const resource& one, ImVec2 at, ImVec2 room);
    small_picture* picture_of(const resource& one);
    std::string key_of(const resource& one) const;
    void draw_waiting();
    void upload(held_picture& into, const content::image& from);
    void retire(held_picture& one);
    template <typename Do> bool guarded(Do&& what);
    void make_again();
    std::string stamp_of(const std::string& id) const;
    void star(const std::string& id);
    void show_file(const resource& one);
    void preview(const resource& one);
    void moving_preview(const resource& one);
    void turning_preview(const resource& one);
    void clips_of_model(const resource& one);
    void face_of_model(const resource& one);
    void flight_of_model(const resource& one);
    void play_move(int index);
    void move_form(const resource& one, const nlohmann::ordered_json& clips,
                   const nlohmann::ordered_json& parts);
    void sprite_preview(const resource& one);
    void sprite_maker(const resource& one, double passed);
    void sprite_as_asked(const resource& one, double passed);
    nlohmann::ordered_json sprite_asked(bool only_shown) const;
    sound_player::maker made_of(const resource& one) const;
    void links(const char* heading_key, const std::vector<std::string>& ids);
    core::result<void> draw_big(const resource& one, const resource_look& look);

    app& app_;
    studio_session& on_;
    SDL_Renderer* renderer_;
    std::shared_ptr<render::gpu_surface> gpu_;
    bool heard_;

    resource_list list_;
    resource_marks marks_;
    std::optional<std::map<std::string, std::vector<std::string>>> uses_;
    std::string find_, kind_; ///< what is looked for (an empty kind: all)
    enum class tab { all, here, starred, recent } tab_ = tab::all;
    bool pictures_ = false; ///< a grid of pictures, not a list
    std::map<std::string, ImVec2> places_;

    // the resource shown
    std::string chosen_;
    std::unique_ptr<resource_viewer> viewer_;
    held_picture big_;
    std::string big_of_, trouble_;
    resource_look look_, drawn_;
    bool turning_ = true, running_ = false;
    std::chrono::steady_clock::time_point last_, busy_, stamped_;
    std::string stamp_; ///< what its files were when it was last made
    nlohmann::ordered_json frames_;
    nlohmann::ordered_json moves_; ///< a model's clips and parts, as `resource.show` tells them
    nlohmann::ordered_json move_form_; ///< the movement being written (null: none)
    int form_index_ = -1;              ///< which of the model's it is (-1: a new one)
    double ticks_ = 0;
    std::string look_name_; ///< the expression shown or to be saved
    /// The form that draws a sprite from the model shown.
    struct sprite_form {
        struct clip_asked {
            std::string clip, tag; ///< (an empty clip: the model stands still)
            bool drawn = false, once = false;
            bool marked = false; ///< moments of it have names
        };
        std::string of; ///< the model's id
        std::vector<clip_asked> clips;
        int ways = 1;                   ///< 1, 4 or 8
        std::size_t shown = 0, way = 0; ///< what of it is played in the form
        nlohmann::ordered_json values;  ///< its numbers, as `sprite.make` calls them
        bool feet = true, replace = false;
        bool marks = true; ///< the marks of its clips become events
        std::string name, licence, source;
        nlohmann::ordered_json drawn_from; ///< what the picture was drawn from
        games::animation::sprite_sheet sheet;
        held_picture picture;
        std::string trouble; ///< why it cannot be drawn
        double ticks = 0;
        std::vector<std::string> says; ///< what the command said
        std::string made;              ///< the sprite it made, as an id
    } sprite_form_;
    sound_player player_; ///< its sound
    // the small pictures
    std::map<std::string, small_picture> small_;
    std::vector<std::string> waiting_;
    std::vector<SDL_Texture*> retired_; ///< taken away when the next frame begins
    std::size_t kept_ = 0;              ///< how many were written
    bool at_once_ = false;

    // a choice for a field
    std::string pick_for_, pick_now_;
    std::vector<std::string> pick_kinds_;
    std::function<void(const resource&)> take_;
    std::function<bool()> still_;

    bool over_ = false; ///< the pointer is over the browser or the Inspector
    std::string open_next_, choose_next_, use_next_; ///< what a click asked for
    std::optional<resource> picked_;
};

} // namespace starspeed::studio
