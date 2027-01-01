#pragma once
// The screen of a 3D scene, `scene3d.<name>`: each tick it runs the scene's script from where it
// waits (when what it waits for has come), puts the bodies and the camera where they are at that
// tick, and starts and stops the sounds the scene asked for; it draws the scene's world from its
// camera with the wide view's painter, then the captions, pictures and rectangles over it, the
// words and the choice up in their boxes, and the fade. The player's keys and pointer go on from
// words or a wait that wait for a key and answer a choice. The skip key is the screen's, not the
// script's: Escape (or any key, as the scene says) drops the story, runs its `on_skip` and ends
// the scene; at a choice Escape takes its default instead. However the scene ends (by itself, by a
// skip, by an error, or as its screen goes with a game left), every sound it started and has not
// stopped is stopped. It takes no page and no request, and is no place to save from: what a
// script asks to be opened waits until it has gone.

#include "content/content.h"
#include "formats/original/model.h"
#include "games/common/flight/sky.h"
#include "games/common/present/presentation.h"
#include "games/common/screens/cinematic_layout.h"
#include "games/common/screens/cockpit_compositor.h"
#include "games/common/screens/cockpit_layout.h"
#include "games/common/screens/cockpit_panel.h"
#include "games/common/screens/sprite_colour.h"
#include "games/common/supply/lighting.h"
#include "games/common/ui/control_schemes.h"
#include "games/common/ui/screen.h"
#include "games/common/ui/talk_boxes.h"
#include "games/wide/scene3d/scene3d_between.h"
#include "games/wide/scene3d/scene3d_director.h"
#include "games/wide/scene3d/scene3d_emitters.h"
#include "games/wide/scene3d/scene3d_script.h"
#include "games/wide/screens/burst_effects.h"
#include "games/wide/screens/drive_burn.h"
#include "games/wide/screens/free_camera.h"
#include "games/wide/screens/hit_effects.h"
#include "games/wide/screens/hull_cover.h"
#include "games/wide/screens/view_banner.h"
#include "games/wide/screens/view_lights.h"
#include "games/wide/screens/wide_view_painter.h"
#include "render/frame.h"
#include "settings/settings.h"

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::scene3d {

/// The model sets a scene's bodies are drawn from, each given a place in the painter's table of
/// catalogues (the high byte of a body's model number) as it is first named.
class model_table {
public:
    /// The game's sets: a set's catalogue by its name (null: none), and the names and radii of its
    /// meshes in order (empty: a catalogue whose objects have numbers only).
    struct source {
        std::function<std::shared_ptr<const formats::model_catalog>(std::string_view)> catalog;
        std::function<std::vector<std::pair<std::string, int>>(std::string_view)> names;
        /// Why a set the game has cannot be read (empty: it can, or the game has none).
        std::function<std::string(std::string_view)> fault{};
        /// What of a mesh of a set can be moved (`content_source::moves_of_model`).
        std::function<core::result<std::shared_ptr<const supply::model_moves>>(
            std::string_view set, std::string_view mesh)>
            moves{};
    };
    explicit model_table(source from) : from_(std::move(from)) {}

    /// Finds `<set>:<entry>` (a mesh's name, or its number from 0).
    core::result<found_model> find(std::string_view set, std::string_view entry);
    /// The catalogues by their places.
    std::vector<const formats::model_catalog*> catalogs() const;
    /// The finder of the scene's world.
    model_finder finder();
    /// What of the mesh `entry` of the set can be moved, or why its file cannot be read: each read
    /// once.
    core::result<std::shared_ptr<const supply::model_moves>> moves(std::string_view set,
                                                                   std::string_view entry);

private:
    source from_;
    std::map<std::string, core::result<std::shared_ptr<const supply::model_moves>>, std::less<>>
        moves_;
    std::vector<std::shared_ptr<const formats::model_catalog>> catalogs_;
    std::map<std::string, int, std::less<>> places_;
};

/// The plain view's places in `layout`'s space: the original games' (320 by 200) taken across and
/// down to the space, so that the view and its lines fill the picture as they fill the original's.
screens::cockpit_layout::plain_place cockpit_plain_place(const screens::cockpit_layout& layout);

class screen final : public ui::screen {
public:
    struct assets {
        std::unique_ptr<director> scene; ///< with its set taken
        std::shared_ptr<scene_script> script;
        std::shared_ptr<model_table> models;
        /// The sky, the dust, the space the picture is drawn in and whether pixels are square.
        screens::cockpit_layout layout;
        /// The space the scene's words and pictures are placed in (the layout's where it is the
        /// same).
        core::layout_space space{};
        present::presentation* presentation = nullptr; ///< what draws the meshes (not owned)
        std::shared_ptr<const space3d::trig> trig;
        /// The samples a pixel the meshes are drawn with, to smooth their edges, read at each
        /// picture (null, or 0 or 1 there: not smoothed). See `render::mesh_layer`.
        std::shared_ptr<const int> antialias;
        /// The lighting the pack asks for (none: it asks for none), and the player's choice of
        /// it, read at each picture (null: the choice of one who never chose). With both, on a
        /// graphics card, the ships and the scenery's second body are lit from the sun shown and
        /// throw shadows on each other.
        std::optional<supply::pack_lighting> lighting;
        std::shared_ptr<const settings::lights_choice> lights;
        /// The colours of the bodies' models (entries 0 to 239; none: those the screen finds).
        std::optional<content::palette> palette;
        /// A picture of the game's by name (null: none).
        std::function<std::shared_ptr<const content::image>(std::string_view)> picture;
        /// Told once as the scene begins (before its script first runs), and once as it ends,
        /// with whether it was skipped.
        std::function<void()> began;
        std::function<void(bool skipped)> ended;
        /// Told as an answer of a choice is taken (the choice's name, the answer's number).
        std::function<void(const std::string& choice, int answer)> chose;
        /// A font of the game's by name, for a box that names one (null: none).
        std::function<std::shared_ptr<const content::font>(std::string_view)> font;
        /// With no player (`--answers`): the answers taken at once, in order, at the choices the
        /// scene puts up (each a number of its script's list; past their end, or one not shown,
        /// the default), and each key waited for pressed at once. None: the player answers.
        std::optional<std::vector<int>> answers;
        /// The colours a choice's menu is drawn in (the scheme of the game's other menus).
        ui::page_scheme menu_scheme{};
        /// Where the lines of `--log` go (none: nowhere).
        std::function<void(const std::string&)> log;
        /// Told last as the scene ends, with its screen (none: nothing).
        std::function<void(const screen&)> done;
        /// What the scene's cockpits are drawn with.
        struct cockpit_art {
            /// A cockpit's panel: its layout, its picture, its lights' places and colours and its
            /// dials' sheets (the game's for `ship`, one of layouts/cockpits/ for a named layout),
            /// or an error with words (none: no cockpit has a panel).
            std::function<core::result<screens::cockpit_panel::assets>(const cockpit_record&)>
                panel;
            /// The ship the panels' lights, bars and dials show: a copy of the player's as it is,
            /// or a new one's fitting (null: none; the bars that read the ship read nothing).
            std::function<std::shared_ptr<const combat::ship_model>(bool new_ship)> ship;
            /// The original games' bracket on the target (null: none), for a layout with no
            /// target mark of its own.
            std::shared_ptr<const content::image> bracket;
            /// The radar's ranges and the fight's pace, and the maths it places its marks with
            /// (null: no marks, the rings only).
            flight::radar::tables radar;
            int pace_percent = 100;
            std::shared_ptr<const flight::flight_math> math;
            /// The craft's panels: the missile's, and each of the cockpit layout's `crafts`
            /// records' own panel and frame (in its order; null: none), all the size of the
            /// layout's space; the colours 0 to 191 the cockpit is shown in (none: the ships');
            /// and the table of the ship's bars that go dark on a craft's panel.
            std::shared_ptr<const content::image> missile_panel;
            std::shared_ptr<screens::cockpit_picture> missile_view; ///< the same in full colour
            struct craft_pictures {
                std::shared_ptr<const content::image> panel, frame;
                std::shared_ptr<screens::cockpit_picture> view; ///< the panel in full colour
            };
            std::vector<craft_pictures> crafts;
            std::optional<content::palette> colours;
            std::array<std::uint8_t, 29> gauge_bars{};
        } cockpit;
        /// What blows and blasts are drawn with (the pack's effects are the scene's, in its
        /// setup).
        struct effect_art {
            /// The sprites of the pack's effects (null: none).
            std::shared_ptr<const screens::blow_art> sprites;
            /// The box a struck shield shows as, one for each of the body's boxes (null: none).
            std::shared_ptr<const formats::model_catalog> shield_box;
            /// Whether the pack shows its blows' flashes and sparks, and the player has them on
            /// (null: on); a blast's burst is shown either way.
            bool blows = true;
            std::shared_ptr<bool> blows_on;
            /// The pixels the picture out of a cockpit moves at a shake of 256 (the fights'
            /// `shake_most`).
            int shake_most = 24;
        } effects;
        /// The game's cinematic views and the player's choices of them: photo mode is offered
        /// where the views are and "Free camera" is on (none: no photo mode).
        std::shared_ptr<const screens::cinematic_layout> views;
        std::shared_ptr<screens::cinematic_choice> camera_choice;
    };
    explicit screen(assets a);
    ~screen() override;
    screen(const screen&) = delete;
    screen& operator=(const screen&) = delete;

    std::string_view name() const override { return name_; }
    core::layout_space layout() const override { return assets_.layout.space; }
    bool asks_player() const override;
    ui::screen_action update(ui::screen_context& ctx) override;
    void draw(ui::screen_context& ctx) override;
    bool uses_escape() const override { return true; }
    /// Photo mode takes the mouse to look with.
    bool captures_mouse() const override { return photo_ != nullptr; }

    /// Photo mode is up (the cinematic view's key): the scene stands, its script is not run, and
    /// a free camera looks at it. Stepping the moment on moves a copy of the scene's bodies by
    /// their motions; leaving goes back to the moment the scene was paused at.
    bool photo_mode() const { return photo_ != nullptr; }
    /// Photo mode's camera (null: not in it).
    const screens::free_camera* photo_camera() const;

    director& scene() { return *assets_.scene; }
    /// From the next tick on, a picture asked for between two ticks (`screen_context::sub_tick`)
    /// shows the bodies and the camera part of the way (see `scene3d_between.h`): a video's
    /// frames. A game being played never asks for it.
    void draw_between_ticks(bool on) { between_on_ = on; }
    /// Where a place of the world (whole units) falls in the picture of a camera, as shares of
    /// its width and height from its top left (none: behind the eye). Of the last picture drawn.
    std::optional<std::array<double, 2>> on_picture(const std::array<std::int64_t, 3>& at) const;
    /// The part of the picture the world was last drawn in, in units of the scene's space, `across`
    /// by `down`: a camera's fills it, a cockpit's is its window. `focal` is how far off a thing as
    /// wide as half a unit would be to take one unit.
    struct world_window {
        int left = 0, top = 0, wide = 0, high = 0, middle_x = 0, middle_y = 0, focal = 0;
        int across = 0, down = 0;
    };
    /// That of the last picture drawn (none: none has been).
    const std::optional<world_window>& drawn_in() const { return drawn_in_; }
    /// Whether the scene has ended (its screen leaves at the update it ended in).
    bool over() const { return over_; }
    /// How it ended.
    bool skipped() const { return skipped_; }
    /// Why it ended in an error of its script's, or of its `on_skip` or `on_end` (empty: none).
    const std::string& failure() const { return failure_; }

    /// With no player (`--answers`, the walk): each choice the scene put up, as it was answered:
    /// its name, the numbers of the answers shown (of the script's list, from 1), its default and
    /// the answer taken.
    struct choice_met {
        std::string name;
        std::vector<int> shown;
        int fallback = 1, taken = 1;
    };
    const std::vector<choice_met>& choices_met() const { return choices_met_; }
    /// Whether the scene has waited for the player: a key (or words that wait for one), or a
    /// choice.
    bool met_input() const { return met_input_; }

    /// The voices the screen has playing for the scene's sounds (for tests).
    std::size_t voices() const { return voices_.size(); }
    /// The flashes and sparks of blows, the marks on the window and the bursts shown (for tests).
    const screens::hit_effects& blows() const { return blows_; }
    const screens::burst_effects& bursts() const { return bursts_; }
    /// The body whose window has the marks (-1: none).
    int marked() const { return marked_; }
    /// Where the picture out of a cockpit is moved by the shake at the tick shown (pixels).
    std::pair<int, int> cockpit_shake() const;

    /// The looks of the boxes, in the picture's units, as the screen draws and points at them
    /// with `font` (for tests): the words box of `said`, and the box of the choice up.
    ui::words_box_look words_look(const saying& said, const content::font& font,
                                  const ui::theme& colours) const;
    /// (Of the answers: the room their menu has; `answers_placed` is the menu itself.)
    ui::answer_list_look answers_look(const choice_up& choice, const content::font& font,
                                      const ui::theme& colours) const;
    ui::placed_answers answers_placed(const render::renderer& r, const choice_up& choice,
                                      const content::font& font, const ui::theme& colours) const {
        return answer_list_.place(r, font, answers_look(choice, font, colours));
    }
    /// (Of the menu: its lines shown, the first of them at its `y`.)
    ui::menu_list_look menu_look(const choice_up& choice, const content::font& font,
                                 const ui::theme& colours) const;

private:
    /// Ends the scene: its sounds stop, its tune as it says, the colours back as they were.
    ui::screen_action finish(ui::screen_context& ctx, bool skipped);
    void play_sounds(ui::screen_context& ctx);
    void stop_voices(audio::cue_player* sound, double seconds);
    void flush_log();
    void move_dust();
    /// The way the stars stream from in the drive, in the world's axes (none: no way: the middle
    /// of the view): of the body the drive goes along, or of `looked_out` (the body a cockpit
    /// shown looks out of; -1: none), or the way the view looks.
    std::optional<std::array<std::int32_t, 3>> drive_way(int looked_out) const;
    bool skip_pressed(const ui::screen_context& ctx) const;
    /// The player at a choice: Escape takes its default; the keys, the pointer and the wheel
    /// choose and take an answer.
    void answer_choice(ui::screen_context& ctx);
    /// The player at a key wait: any key, button or click but Escape (and, for words waiting,
    /// those that turn their pages) goes on.
    void press_key(ui::screen_context& ctx);
    /// The pages of the words up: new words from their first page, the keys, the wheel and a
    /// click turning them.
    void turn_pages(ui::screen_context& ctx);
    /// The choice's answers in its box, put afresh as a new choice comes up.
    void show_choice(const ui::screen_context& ctx);
    /// The font a box names (the screen's own where it names none, or one the game has not).
    const content::font& font_of(const ui::screen_context& ctx, const std::string& name);
    /// The measures and places of the boxes in the picture, for its body font.
    struct box_base {
        int text = 9, row = 10, margin = 6, pad = 4, button_h = 14, step = 16;
        render::rect words{};
    };
    box_base base_of(const content::font& font, const ui::theme& colours) const;
    /// A box's record with its places and sizes put in the picture's units.
    ui::box_record in_picture(ui::box_record record) const;
    /// Where the scene's words box is, in the picture.
    render::rect words_area(const box_base& base) const;
    /// The lines of a menu choice shown with `selected` the chosen one: their look, how many
    /// there is room for and the first of them.
    struct menu_window {
        ui::menu_list_look look;
        int rows = 1, first = 0;
    };
    menu_window menu_window_of(const choice_up& choice, int selected, const content::font& font,
                               const ui::theme& colours) const;
    /// The bar beside a menu's lines (there is one only where they are more than are shown).
    ui::scroll_bar menu_bar(const menu_window& w, int count) const;
    /// How many pages the words take in their box.
    int pages_of(const ui::screen_context& ctx, const saying& said);
    /// Whether a control that turns pages was used with words up that have more than one: Left,
    /// Right, Page Up, Page Down, the wheel, or a click in their box while there is more. It turns
    /// the pages, and neither skips the scene nor goes on.
    bool pages_take_input(const ui::screen_context& ctx);
    /// Whether the wheel, where the pointer is, scrolls the answers up.
    bool wheel_is_the_answers(const ui::screen_context& ctx);
    struct words_state {
        int serial = 0;
        ui::words_box box;
    };
    /// The state of the box `said` is in, at the first page of new words.
    words_state& words_shown(const saying& said);
    /// Turns the words up to their next page; false where each shows its last.
    bool next_page(const ui::screen_context& ctx);
    /// What photo mode holds.
    struct photo_state {
        screens::free_camera camera;
        combat::wide::vec anchor;
        int viewer = 0;
        std::optional<combat::wide::free_eye> eye_before; ///< the fight's, as it was entered
        std::optional<world> held; ///< the bodies as paused at, once the moment has been stepped
        int step_held = 0;
        std::int64_t stepped = 0;       ///< the ticks the moment has been stepped on by
        std::optional<emitters> trails; ///< the particles as paused at, kept with `held`
    };
    std::unique_ptr<photo_state> photo_;
    screens::view_banner photo_banner_;
    std::optional<world_window> drawn_in_;
    int picture_per_unit_ = 0; ///< while a picture is made to be saved (0: the screen's own)
    void enter_photo();
    void leave_photo();
    ui::screen_action photo_update(ui::screen_context& ctx);
    /// The hulls the camera is kept out of.
    std::vector<screens::camera_hull> photo_hulls() const;

    /// Units of the scene's space in the picture's.
    int across(int x) const;
    int down(int y) const;
    void draw_boxes(ui::screen_context& ctx);

    /// A cockpit's panel and the colours it is shown in, made the first time it is drawn (none: it
    /// has no layout, or its panel could not be had).
    struct cockpit_panel_of {
        std::unique_ptr<screens::cockpit_panel> panel;
        content::palette colours;
    };
    cockpit_panel_of* panel_of(int cockpit, const content::palette& colours);
    std::shared_ptr<const combat::ship_model> ship_of(const cockpit_record& cockpit);
    /// The focal length of a cockpit's view `across` units wide.
    static int cockpit_focal(const cockpit_record& cockpit, const screens::cockpit_layout& layout,
                             int across);
    /// What the cockpit's view has over it: the sight, the target's mark, the radar, the line
    /// under the view and the dials' plates (`hud` layout), or the plain view's sight and lines.
    void draw_cockpit_hud(ui::screen_context& ctx, const cockpit_record& cockpit,
                          const cockpit_readings& readings, const screens::cockpit_layout& layout,
                          int eye, const space3d::view_window& window,
                          const present::view3d& view3d, const combat::ship_model* ship);
    /// What a craft's view has over it: the frame, the sight, the radar and the view's word.
    void draw_craft_hud(ui::screen_context& ctx, const cockpit_record& cockpit,
                        const cockpit_readings& readings, int eye,
                        const space3d::view_window& window, const combat::ship_model* ship);
    /// The target turning in the display of the cockpit's panel, drawn into `target`.
    void draw_target_display(const screens::cockpit_layout& layout, int target,
                             present::paint_target paint);
    /// The word that names the view, at (`x`, `y`), as the readings say, in `layout`'s colours and
    /// font.
    void draw_view_label(ui::screen_context& ctx, const screens::cockpit_layout& layout,
                         const cockpit_readings& readings, int x, int y);
    /// The place of the craft's panel a cockpit of `layout` "craft" is flown from, and its own
    /// pictures (null: the missile's).
    const screens::cockpit_layout::missile_place& craft_place(const cockpit_record& cockpit) const;
    const assets::cockpit_art::craft_pictures* craft_art(const cockpit_record& cockpit) const;

    assets assets_;
    between between_;
    std::optional<emitters>
        emitters_; ///< what gives off the scene's particles (none: nothing does)
    bool between_on_ = false;
    double shown_at_ = 0; ///< what `shown_at` gives for the picture being drawn
    std::string name_;
    bool begun_ = false, over_ = false, skipped_ = false;
    std::string failure_;
    std::vector<choice_met> choices_met_;
    bool met_input_ = false;
    /// The drive's burns made so far, by level and phase, each with the glows' colours it was made
    /// in (made again in its place where they change). Made before the painter that draws them, so
    /// that they outlive it.
    struct burn_made {
        std::vector<std::array<std::uint8_t, 3>> colours;
        std::unique_ptr<present::mesh_model> mesh;
    };
    std::map<std::pair<int, int>, burn_made> burns_;
    /// The beads of the models' lamps, one for a lamp and a step of its brightness, each made once.
    screens::lamp_beads beads_;
    std::unique_ptr<present::model_painter> painter_;
    screens::cockpit_compositor compositor_;
    screens::wide_view_painter view_;
    flight::sky sky_;
    flight::dust dust_;
    std::array<std::uint8_t, screens::layer_colours::most> sky_entries_{}, dust_entries_{};
    int sky_entry_count_ = 0, dust_entry_count_ = 0;
    std::array<int, 3> dust_at_{};
    bool dust_placed_ = false;
    int dust_pace_ = 100; ///< per cent: how far the specks go for the way the eye goes
    std::array<std::uint8_t, 256> colours_{};
    render::mesh_layer mesh_layer_;
    render::mesh_layer fade_layer_; ///< the fade's cover, over a picture with meshes
    /// The scene's own sound numbers and the voices playing them, and the player they were
    /// started on.
    std::map<int, audio::voice_id> voices_;
    audio::cue_player* sound_ = nullptr;
    /// The colours as the scene found them (put back as it ends).
    std::optional<content::palette> found_palette_;
    std::map<int, std::optional<cockpit_panel_of>> panels_;
    /// What is in full colour of the panel of each craft looked out of, by its cockpit.
    std::map<int, screens::cockpit_view> craft_views_;
    /// The pictures laid over the scene that are in full colour, for a display of 256 colours.
    screens::sprite_pictures overlays_kept_{16};
    screens::kept_pictures frames_kept_; ///< the crafts' frames in full colour, as drawn
    std::array<std::shared_ptr<const combat::ship_model>, 2> ships_;
    std::array<bool, 2> ships_asked_{};
    /// The words boxes by name, with the serial of the words they show.
    std::map<std::string, words_state, std::less<>> words_;
    ui::answer_list answer_list_;
    ui::menu_list menu_list_;
    ui::scheme_finder scheme_;
    /// Puts the colours that are no entries, of what is drawn over the picture, in some that
    /// nothing in the picture as it stands is drawn in (`places_now_`: null where there is none).
    void place_colours(render::renderer& r);
    /// The entry `colour` is drawn in.
    int entry_of(int colour) const { return places_now_ ? places_now_->entry(colour) : colour; }
    ui::kept_places places_;
    ui::colour_places* places_now_ = nullptr;
    int menu_widest_ = 0;  ///< the widest of a menu choice's lines, in its font
    int menu_first_ = 0;   ///< the first of a menu choice's lines shown
    int choice_shown_ = 0; ///< the serial of the choice whose answers are in the lists
    std::size_t answered_ = 0; ///< of `assets_.answers`, those taken
    std::map<std::string, std::shared_ptr<const content::font>, std::less<>> fonts_;
    int frames_ = 0; ///< frames of the cockpit's clock (the sight's)
    std::uint16_t target_spin_ = 0; ///< how far the target in the display has turned
    /// The blows' flashes and sparks and the window's marks, and the bursts of the blasts, moved
    /// on a frame each four ticks.
    screens::hit_effects blows_;
    screens::burst_effects bursts_;
    /// The hulls of the picture being drawn, which hide what of those is behind them (none where
    /// the lights are off).
    screens::hull_cover hulls_;
    int marked_ = -1;
    /// The bodies the blows' effects and the marks are of: each one's slot and its serial there,
    /// so that what the slot holds after the body is gone takes none of them.
    std::map<int, std::uint64_t> struck_;
    /// Takes the blows the scene struck in this tick, and moves the effects on at a frame.
    void show_blows(bool frame);
    bool blows_shown() const;
    /// The glows of the bodies that glow, as seen from `eye` through `window`, as discs over the
    /// picture: for a presentation that draws no meshes (with meshes the glows are the drive's
    /// burns, drawn with the bodies: see `burn_of`).
    void draw_glows(render::renderer& r, int eye, const space3d::view_window& window);
    /// The level the lighting is drawn at (off: none; also where the pack asks for none).
    settings::lights_choice lighting_level() const;
    /// The lamps that shine in this picture, seen from `eye`: the models' own, a drive's flame,
    /// shots, blows and blasts.
    std::vector<render::lamp> lamps_of_scene(int eye, const content::palette& palette) const;
    /// The scene's particles, `part` 65536ths of the way from the tick before to the last where
    /// the picture is between them, for a view from the body `eye`.
    std::vector<present::view_particle> particles_of_scene(int eye, std::int32_t part) const;
    /// How far a script has turned down the lamps of the body in `slot`, in the order of its
    /// model's lamps.
    present::lamp_levels lamp_levels_of(int slot) const;
    /// The glowing beads of the lamps that are on of the body in `slot`, as meshes in the model's
    /// space.
    void draw_beads(int slot, const present::draw_object& drawn, present::model_painter& painter);
    /// The tick the picture shows, `part` 65536ths of the way from the one before where pictures
    /// between ticks are asked for.
    double shown_at(std::int32_t part) const;
    /// Works out the sun this picture, seen from `eye`, is lit by (none where the lighting is off
    /// or the system shows no sun), and takes the worlds among `seen` that may hide it.
    std::optional<render::sun_light> sun_of(int eye,
                                            std::span<const screens::seen_wide> seen);
    /// How much of the sun reaches `item` (none: it keeps its own light).
    std::optional<float> sun_reaching(const screens::seen_wide& item) const;
    /// The sun of this picture, and the worlds that may hide it.
    screens::view_sun sun_;
    /// The burn of the glows at `level` and flicker `phase`, in the colours `palette` has for them.
    const present::mesh_model* burn_of(int level, int phase, const content::palette& palette);
};

} // namespace starspeed::games::scene3d
