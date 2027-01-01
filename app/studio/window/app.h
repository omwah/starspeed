#pragma once
// What the window holds, and what its panels ask of it. Every look at the pack and every change
// to it goes through `run` (the commands of studio/core/commands.h).

#include "content/content.h"
#include "engine/render/gpu_surface.h"
#include "studio/core/commands.h"
#include "studio/core/looks.h"
#include "studio/core/ship_plan.h"
#include "studio/window/path_model.h"
#include "studio/window/room_view.h"
#include "studio/window/stage.h"
#include "studio/window/theme.h"
#include "studio/window/timeline.h"
#include "studio/window/video_panel.h"
#include "studio/window/view_controls.h"

#include <SDL3/SDL.h>
#include <array>
#include <chrono>
#include <filesystem>
#include <imgui.h>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

/// The ticks of the game's clock in a second.
inline constexpr double ticks_a_second = 70.0;

class talk_view;
class encounter_view;
class ship_view;
class part_view;
class item_view;
class sound_view;
class system_view;
class word_view;
class resource_panel;
class particle_view;

/// The kind of work the window shows.
enum class workspace { scene, talk, room, encounter, system, ship, part, words, sound, item };

/// A panel's name to Dear ImGui: its words, and an id that stays the same in every language.
std::string panel(const char* which);

/// `tick` in seconds, to `places` places.
std::string seconds(std::int64_t tick, int places = 2);

/// A track's name: a body's id, else the words of its kind.
std::string track_name(const timeline_track& track);

/// What is chosen, and so what the inspector shows.
struct selection {
    enum class kind { nothing, body, camera, call, clip };
    kind what = kind::nothing;
    std::string name;      ///< a body's or camera's id
    std::size_t track = 0; ///< a call's place in the timeline
    std::size_t item = 0;
    std::int64_t clip = 0; ///< a timeline clip's number
};

struct scene_entry {
    std::string name;
    std::string script;    ///< empty: no script registers it
    std::string script_is; ///< whose the script is
};

/// A clip of the playlist held by the pointer: moved, or its end drawn out.
struct clip_drag {
    std::int64_t clip = 0; ///< 0: none
    bool resize = false;
    bool cut = false;         ///< the cut at the start of the shot `clip` is moved
    double at = 0, beats = 0; ///< as they are when let go
    std::string row;          ///< the row it is over
    float from = 0;           ///< where the pointer took it
    bool moved = false;
};

/// A handle of a camera's path held by the pointer (camera_path.cpp).
struct path_drag {
    std::int64_t clip = 0; ///< 0: none
    std::string handle;
    bool side = false;                  ///< held in the view from the side
    float scale = 1;                    ///< as it was when taken, so that the picture stays still
    std::array<double, 2> middle{0, 0}; ///< likewise
    json changed;                       ///< the values as they are with the handle where it is
};

/// The camera's path drawn over the preview, the scene seen from outside (camera_view.cpp).
struct path_view {
    bool on = true;        ///< shown while a movement of the camera is chosen
    std::int64_t clip = 0; ///< the clip it was fitted to
    std::string movement;
    double yaw = 35, down = 30, distance = 3000; ///< where it is looked at from
    stage_point centre{};                        ///< in the path's own axes
    std::string handle;                          ///< the circle held (empty: none)
    std::string last;                            ///< the one last held, which F looks at
    std::optional<pull> pulled;                  ///< what the pointer does with the view
    json changed;                                ///< the values with it where it is
};

/// A place a ship's movement can be taken by: where it is in the world, and what says it.
struct ship_handle {
    /// What a handle let go changes.
    enum class kind {
        start,  ///< the place the set file gives the body
        place,  ///< the value of the movement named as the handle is
        offset, ///< likewise, a place kept beside another body
        dock,   ///< the body docked at
        turn    ///< how far an orbit goes round, and how wide
    };
    kind what = kind::place;
    std::string name;
    plan_point at{};
    json place;      ///< as the clip or the set file has it (null: not a place)
    place_axes axes; ///< those its numbers are measured in
};

/// The way of the ship movement chosen, as the game flies it (path_model.cpp).
struct ship_path {
    std::string key; ///< the clip and the scene it was flown in
    std::vector<plan_point> trail;
    std::vector<ship_handle> handles;
    std::vector<std::pair<std::string, plan_point>> docks; ///< the bodies with a dock
    plan_point centre{};                                   ///< of an orbit
    double start = 0;                                      ///< its starting heading, in degrees
};

/// The lighting of the scene shown, and the lamps and emitters of the body chosen (light_view.cpp).
struct light_view {
    /// Forgets what was chosen, held or about to be put, as another scene is opened.
    void let_go() {
        last.clear(), light.clear(), emitter.clear(), held.clear();
        adding = adding_emitter = turning = false;
        moved = json::object();
    }

    std::string way;            ///< how the preview draws it (empty: as the machine can)
    bool read = false;          ///< what follows is of the pack as it is
    json told = json::object(); ///< what `lighting.show` says of the scene
    std::string trouble;        ///< why it could not say it (empty: it did)
    bool whole_pack = false;    ///< the strengths shown are the pack's, not the scene's own
    std::string of, last;       ///< the body the rest is of, and the one before the pack changed
    std::string model;          ///< its model (empty: none that takes lamps)
    json lights = json::array(), parts = json::array();
    json emitters = json::array(); ///< what gives particles off on it
    std::size_t scenes = 0;        ///< how many scenes have the model
    model_shape shape;
    std::string light;           ///< the lamp chosen (empty: none)
    std::string emitter;         ///< the emitter chosen, where no lamp is (empty: none)
    bool adding = false;         ///< the next click on the hull puts a lamp there
    bool adding_emitter = false; ///< or an emitter
    bool around = false;         ///< the preview looks at the body from outside
    std::string fitted;          ///< the scene, body and model that view was fitted to
    double yaw = 215, down = 25, distance = 2000;
    stage_point centre{};       ///< what it looks at, in the body's axes
    std::optional<pull> pulled; ///< what the pointer does with that view
    std::string held; ///< `light:` or `emitter:` and the id of what the pointer holds (or empty)
    bool turning = false;
    double tip_depth = 0;
    json moved = json::object(); ///< what it is then to have
};

/// A picture as the window draws it.
struct texture {
    SDL_Texture* held = nullptr;
    int width = 0, height = 0;
};

class app {
public:
    /// What draws the previews (null: software).
    std::shared_ptr<render::gpu_surface> gpu() const { return gpu_; }
    /// The Encounter view (null: not opened yet).
    encounter_view* encounters() { return encounters_.get(); }
    /// The Systems view (null: not opened yet).
    system_view* systems() { return systems_.get(); }
    /// The Ships view (null: not opened yet).
    ship_view* ships() { return ships_.get(); }
    /// The Parts workspace, once it was opened.
    part_view* parts() { return parts_.get(); }
    /// The Words workspace, once it was opened.
    word_view* words() { return words_.get(); }

    /// The Sounds workspace, once it was opened.
    sound_view* sounds() { return sound_view_.get(); }

    /// The Items workspace, once it was opened.
    item_view* items() { return items_.get(); }
    /// The Room view (null: not opened yet).
    room_view* rooms() { return room_.get(); }
    /// The browser of everything the pack has.
    resource_panel& resources() { return *resources_; }
    /// The kinds of particles, as the panels show and change them.
    particle_view& particles() { return *particles_; }
    /// After a change to a kind of particles: what is shown is drawn with it.
    void particles_changed();

    app(studio_session& on, SDL_Window* window, SDL_Renderer* renderer,
        std::shared_ptr<render::gpu_surface> gpu);
    ~app();
    app(const app&) = delete;
    app& operator=(const app&) = delete;

    /// Draws one frame's panels (between `ImGui::NewFrame` and `ImGui::Render`).
    void frame();
    /// The window asked to close: it does at once, or asks first about changes not saved.
    void close_asked();
    bool open() const { return open_; }
    /// Shows `trouble` in the hint bar.
    void tell(std::string trouble);
    const std::string& hint() const { return hint_; }
    /// Shows `words` in the hint bar.
    void say(std::string words);
    /// Turns to the Room workspace, with the room `name` (empty: the pack's first) and the thing
    /// `select` of it.
    void open_room(const std::string& name, const std::string& select = {});
    /// After a change to a room, an encounter or a star system.
    void room_changed();
    /// Turns to the Encounter workspace, with the encounter `name` (empty: the pack's first) and
    /// `select` of it (`player`, `ship:<number>`).
    void open_encounter(const std::string& name, const std::string& select = {});
    /// Turns to the Systems workspace, with the star system that files call `name` (empty: the one
    /// it showed, else the pack's first).
    void open_system(const std::string& name);

    /// Turns to the Ships workspace, with the ship `name`: `player`, a craft's name, or a people's
    /// kind of ship as `orrow/hammer` or alone (empty: the one it showed, else the player's).
    void open_ships(const std::string& name);

    /// Turns to the Parts workspace, with the part `name`: its id or its name (empty: the one it
    /// showed, else the first).
    void open_parts(const std::string& name);
    /// Turns to the Sounds workspace, with the sound `name` of `cues.json`, or with a sound file of
    /// the pack (empty: the one it showed).
    void open_sounds(const std::string& name);

    /// Turns to the Words workspace: `name` is a place of words (`file#place`), else what is looked
    /// for in them (empty: as it was, `all`: every word).
    void open_words(const std::string& name);

    /// Turns to the Items workspace, with the item `name`: its id or its name (empty: the one it
    /// showed, else the first).
    void open_items(const std::string& name);

    // ---- the interface's size ---------------------------------------------------------------
    /// The size the window starts at: the style is at `percent` already, `display` is the size of
    /// the display, and a choice made from here on is kept in `keep` (empty: not kept).
    void start_size(int percent, int display, std::filesystem::path keep);
    /// The folder such choices are kept in (empty: they are not kept).
    const std::filesystem::path& kept_in() const { return size_kept_in_; }
    /// Whether the Encounter workspace has its panels under tabs, for want of room.
    bool narrow() const { return narrow_; }
    /// Shows the whole interface at `percent` (none: the display's own size) from the next frame,
    /// and keeps the choice.
    void choose_size(std::optional<int> percent);
    /// The size shown, in per cent.
    int size_shown() const { return size_; }

    void open_scene(const std::string& name);
    /// Turns to the Scene workspace.
    void show_scene();
    workspace shown_workspace() const { return space_; }
    const std::string& scene_shown() const { return scene_; }
    void seek(std::int64_t tick);
    void select_member(const std::string& what);

    // ---- actions -----------------------------------------------------------------------------
    /// Runs a command; none where it is refused (the hint bar says why).
    std::optional<json> run(const std::string& command, const json& args, bool shown = true);
    void save();
    void undo();
    void redo();
    /// Reads the pack again and starts the game's preview afresh.
    void reload();
    /// After a change to the set of the scene shown.
    void changed();
    void play_or_pause();
    void play_in_game();
    /// Why Play in the game cannot be pressed now, in a sentence (empty: it can).
    std::string why_not_played() const;
    /// The corners of its button, as last drawn.
    const std::array<ImVec2, 2>& play_button() const { return play_button_; }
    /// Opens the box that makes a video of the scene shown.
    void make_video();
    /// Shows the Talk workspace, at a conversation and a state of it if named.
    void show_talk(const std::string& name = {}, const std::string& state = {});

    // ---- timeline scenes (editor.cpp) -------------------------------------------------------
    /// The timeline of the scene shown (null: the scene is none the studio can change).
    const json& timeline_model() const { return model_; }
    /// Changes the timeline by a command (its `scene` is filled in) and shows the change.
    std::optional<json> edit(const std::string& command, json args);
    /// Puts a resource of the pack on the timeline shown at `beat`; `row` is the playlist's row it
    /// is let go on (empty: none).
    void drop_resource(const std::string& id, const std::string& row, double beat);
    /// Where a time of a row of the playlist was last drawn (none: there is no such row).
    std::optional<ImVec2> playlist_place(const std::string& row, double beat) const;
    /// Where the circle `handle` of a camera's path was last drawn, seen from above or from the
    /// side (none: not drawn yet).
    std::optional<ImVec2> path_handle(const std::string& handle, bool side) const;
    /// How the preview draws the lighting: off, medium, high or no-card.
    std::string lights_drawn() const;
    void draw_lights(const std::string& way);
    /// Whether the preview looks at the body chosen from outside, so that its lamps are in reach.
    void look_around(bool on) { lights_.around = on; }
    /// The lamp chosen, and one put where the hull is next clicked.
    const std::string& light_chosen() const { return lights_.light; }
    /// Why the lighting of the scene cannot be shown (empty: it can).
    const std::string& lighting_trouble() const { return lights_.trouble; }
    void choose_light(const std::string& id) { lights_.light = id; }
    void add_light() { lights_.adding = true; }
    /// Likewise for the emitters of the body chosen.
    const std::string& emitter_chosen() const { return lights_.emitter; }
    void choose_emitter(const std::string& id) { lights_.emitter = id; }
    void add_emitter() { lights_.adding_emitter = true; }
    /// Where the line of the cut at the start of the shot `id` was last drawn on the playlist.
    std::optional<ImVec2> cut_line(std::int64_t id) const;
    /// Likewise for a circle drawn over the preview.
    std::optional<ImVec2> preview_handle(const std::string& handle) const;

    /// Makes a timeline scene `name`, with the set of the scene `from` (empty: an empty one),
    /// saves it and opens it.
    bool new_timeline(const std::string& name, const std::string& from);

    fonts font;

private:
    friend class talk_view;
    friend class part_view;
    friend class sound_view;
    friend class item_view;
    friend class trade_pictures;
    friend class resource_panel;
    void read_pack();
    void read_scene();
    /// Stops what the scene plays, as another workspace is shown.
    void leave_scene();
    /// Has a move that waits for the arrow keys to rest made at once (see system_view).
    void put_waiting();
    void open_stage();
    void refresh_picture();
    void watch_files();
    void advance();
    void keys();
    void apply_size();
    /// Makes the docked panels wider or narrower by `by` (panels.cpp).
    void widen_panels(float by) const;
    void upload(texture& into, const content::image& picture);

    // panels (panels.cpp, playlist.cpp)
    void menu_and_transport();
    void hint_bar();
    void dock();
    static void arrange_scene(ImGuiID space, ImVec2 size);
    void scene_contents();
    void drop_on_playlist(const std::vector<std::pair<std::string, std::string>>& rows, ImVec2 at,
                          float scale, double length);
    void preview();
    void inspector();
    void playlist();
    void close_question();
    // editor.cpp
    void read_model();
    void timeline_playlist();
    std::pair<const json*, std::string> chosen_clip() const;
    void clip_inspector();
    void other_clip_fields(const json& clip, json& values) const;
    void movement_length_fields(const json& clip, json& values) const;
    void when_fields(const json& clip, json& values) const;
    /// The path of a movement's clip seen from above and from the side, with handles
    /// (camera_path.cpp): the change a handle let go makes.
    std::optional<path_edit> inspector_path(const json& clip, const json& movement);
    /// The path of a movement's clip with its handles; none where none can be drawn
    /// (path_model.cpp).
    std::optional<path_model> movement_path(const json& clip, const json& movement);
    void read_ship_path(const json& clip, const json& movement);
    /// The chosen clip where it is a movement whose path is drawn over the preview (null: the
    /// preview shows the scene's own cameras).
    const json* path_shown() const;
    const json* movement_of_clip(const json& clip) const;
    /// Puts the preview's viewpoint where the path shown is seen from, or back (camera_view.cpp).
    void aim_preview();
    /// The path over the preview's picture, at `at` of `size`, and what the pointer does there.
    void camera_over_preview(ImVec2 at, ImVec2 size);
    // light_view.cpp
    struct hull_place {
        stage_point at{}, out{};
    };
    void read_lights();
    bool lit() const;
    bool edit_light(const std::string& command, const json& args);
    std::vector<std::string> lights_of_body(const std::string& body) const;
    std::vector<std::string> emitters_of_body(const std::string& body) const;
    /// The clips of the model of a body of the set.
    std::vector<std::string> clips_of_body(const std::string& body) const;
    /// The expressions its face has.
    std::vector<std::string> expressions_of_body(const std::string& body) const;
    /// The named parts of a body's model, and the other bodies of the set whose models have any.
    std::vector<std::string> parts_of_body(const std::string& body) const;
    std::vector<std::string> holders_of(const std::string& body) const;
    /// (By the model, each read once.)
    struct moved_names {
        std::vector<std::string> clips, parts, expressions;
    };
    /// What of a body's model can be moved (null: it has none).
    const moved_names* moves_of_body(const std::string& body) const;
    mutable std::map<std::string, moved_names> model_moves_;
    std::vector<std::string> pieces_of_body(const std::string& body, const char* list) const;
    void lights_choice();
    void strengths_inspector();
    void lights_inspector();
    void emitters_inspector();
    void put_on_hull(const hull_place& place, const std::string& effect);
    bool lights_shown() const;
    /// Looks at all there is again, in the view from outside.
    void show_all_outside();
    bool aim_at_lights();
    std::optional<hull_place> hull_under(const std::array<double, 2>& share);
    void lights_over_preview(ImVec2 at, ImVec2 size);
    void new_scene_question();
    void add_menu(const std::string& row, double beat);
    void hear();
    double snapped(double beats) const;

    studio_session& on_;
    SDL_Window* window_;
    SDL_Renderer* renderer_;
    std::shared_ptr<render::gpu_surface> gpu_;

    // the pack
    std::string pack_name_;
    std::vector<scene_entry> scenes_;
    std::vector<std::string> problems_;
    bool can_undo_ = false, can_redo_ = false;

    // the scene shown
    std::string scene_;
    json set_;                ///< its set file (null: none, or one the game does not read)
    std::string set_trouble_; ///< why the game does not read it
    std::string find_here_;   ///< what is looked for among its bodies and cameras
    std::string given_;       ///< what its script is given, as JSON text
    std::string answers_;     ///< the answers taken at its choices, as `1,2` (empty: the defaults)
    scene_timeline timeline_;
    std::string timeline_trouble_;
    std::unique_ptr<stage> stage_;
    std::string stage_trouble_;
    std::optional<std::filesystem::file_time_type> set_time_;

    // the time line
    std::int64_t tick_ = 0;
    std::int64_t shown_ = -1;
    bool playing_ = false, loop_ = false;
    std::chrono::steady_clock::time_point play_from_, watched_;
    std::int64_t play_tick_ = 0;
    float beats_a_minute_ = 120;
    float zoom_ = 0; ///< points a tick in the playlist (0: the whole scene fits)

    video_panel video_;
    std::unique_ptr<room_view> room_;
    std::unique_ptr<encounter_view> encounters_;
    std::unique_ptr<system_view> systems_;
    std::unique_ptr<ship_view> ships_;
    std::unique_ptr<part_view> parts_;
    std::unique_ptr<word_view> words_;
    std::unique_ptr<sound_view> sound_view_;
    std::unique_ptr<item_view> items_;
    texture picture_;
    std::unique_ptr<resource_panel> resources_;
    std::unique_ptr<particle_view> particles_;
    selection chosen_;
    // a timeline scene
    json model_, movements_, sounds_;
    std::string pattern_; ///< the pattern the playlist shows (empty: the scene)
    int snap_ = 1;        ///< quarters of a beat clips are put to
    clip_drag drag_;
    path_drag path_drag_;
    path_view path_view_;
    light_view lights_;
    ship_path ship_path_;
    std::map<std::int64_t, ImVec2> cut_lines_;
    std::map<std::string, float> playlist_rows_; ///< the middle of each, as last drawn
    float playlist_left_ = 0, playlist_scale_ = 0;
    /// A resource let go on the playlist: its id, the row and the beat.
    struct let_go {
        std::string id, row;
        double beat = 0;
    };
    std::optional<let_go> dropped_;
    std::map<std::string, ImVec2> preview_handles_;
    std::map<std::pair<std::string, bool>, ImVec2> path_handles_;
    std::string menu_row_;
    double menu_beat_ = 0;
    bool naming_ = false, copy_set_ = true;
    std::string new_name_;
    SDL_AudioStream* device_ = nullptr;
    bool muted_ = false;
    workspace space_ = workspace::scene;
    std::unique_ptr<talk_view> talk_;
    bool scene_stale_ = false; ///< the pack was changed while the scene was not shown
    std::string hint_, last_command_;
    bool hint_bad_ = false;
    bool open_ = true, asking_ = false, reset_layout_ = false, first_frame_ = true;
    int size_ = 100, wanted_size_ = 100, display_size_ = 100;
    std::filesystem::path size_kept_in_;
    std::array<ImVec2, 2> play_button_{};    ///< the corners of Play in the game, once drawn
    float top_height_ = 0, hint_height_ = 0; ///< as they were last drawn (0: not drawn yet)
    std::array<ImGuiID, 11> dock_spaces_{};  ///< the workspaces' dockspaces, once drawn
    bool narrow_ = false;                    ///< the Encounter workspace's panels are under tabs
};

} // namespace starspeed::studio
