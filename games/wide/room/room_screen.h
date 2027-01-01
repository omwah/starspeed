#pragma once
// The screen of a room, `room.<name>`: a picture the player points into. Each tick it runs the
// room's script where what it waits for has come, takes the player's pointer and keys, and plays
// the objects' sprites on a tick; it draws the backdrop, the objects in their order, the captions,
// and over what is pointed at its name (with a frame about it where the keys chose it).
//
// (Where the set file gives the arrows to walking, they walk the player's actor while they are
// held, and Tab and a pad's shoulders alone go through the things. Where its script takes
// the arrows (`r.arrows`), the room does nothing with them, and what is pointed at stays so.
// Where the set file gives the keys to playing the actor, one key more acts on the thing nearest to
// it, which is shown with that key's name, as a click on it would, and one has it jump. The space
// bar is that one, and the act key's again while words or a choice are up.)
//
// The pointer points at what is under it, and a click acts on it (its `on_click`); Tab and the
// arrows (a pad's shoulders and its pad) go from one thing pointed at to the next, and Return (a
// pad's South) acts on the one chosen. While a handler that blocks runs, nothing is pointed at
// and nothing acted on: only the leave key (Escape, a pad's East) does anything, and it leaves the
// room however it is (unless the room says it leaves only by its script). However the room is
// left, every sound it started and has not stopped is stopped. It takes no page and no request,
// and is no place to save from: what a script asks to be opened waits until it has gone.
//
// In a room with a player's actor and walkable areas, a click on the floor (on nothing pointed
// at) walks the actor there, and acting on an object that has a `walk_to` (by the pointer or the
// keys) walks the actor there first and acts on it as the actor arrives (another click meanwhile
// goes where it points instead; a hidden player's actor is walked by no click, and a click whose
// walk is refused does nothing). Actors are drawn at the room's scale for where they stand, and the
// backdrop's walk-behinds over what stands behind them.
//
// Words said in the room stand in boxes over the objects that say them (the speech-skip key, the
// act key, ends those a handler waits on), and a choice's answers in a strip at the bottom, taken
// with the pointer, the arrows and Tab, Return or a pad. A talk a script asks for is shown in the
// room the same way, its words over the object that speaks for it and its offers in the strip, or,
// where the player has asked for talks as menus, on the talk's own page over the room.

#include "content/content.h"
#include "games/common/present/presentation.h"
#include "games/common/screens/cinematic_layout.h"
#include "games/common/screens/cockpit_parts.h"
#include "games/common/screens/talk_host.h"
#include "games/common/screens/talk_presenter.h"
#include "games/common/supply/lighting.h"
#include "games/common/ui/colour_places.h"
#include "games/common/ui/control_schemes.h"
#include "games/common/ui/screen.h"
#include "games/common/ui/talk_boxes.h"
#include "games/wide/room/live_pictures.h"
#include "games/wide/room/people_look.h"
#include "games/wide/room/room_director.h"
#include "games/wide/room/room_particles.h"
#include "games/wide/room/room_script.h"
#include "games/wide/room/window_glass.h"
#include "games/wide/room/words_font.h"
#include "games/wide/screens/view_banner.h"
#include "settings/settings.h"

#include <array>
#include <bitset>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::games::room {

class screen final : public ui::screen {
public:
    struct assets {
        std::unique_ptr<director> room;
        std::shared_ptr<room_script> script;
        /// The picture behind it (null: none, the set's colour under everything).
        std::shared_ptr<const content::image> backdrop;
        int colour = 0; ///< what is under everything, as a layout holds a colour
        /// The game's palette, for a backdrop in full colour, which has none: the sprites, the
        /// words and the entry under everything are in it (none: the first sprite's that has one).
        std::optional<content::palette> colours;
        /// The entries of `colours` the pack states: the others are those of the first sprite that
        /// has a palette, where one has.
        std::bitset<256> stated = std::bitset<256>().set();
        /// The room's windows, each with the mask of its glass (null: the whole pane is glass),
        /// and the picture of what is outside one, of that many pixels: none where it cannot be
        /// told, and the backdrop then shows what is painted there. It is asked for once for each
        /// window, as the room is first drawn (a room that is never drawn takes none).
        struct glazing {
            window_record window;
            std::shared_ptr<const content::image> glass;
        };
        std::vector<glazing> windows;
        std::function<std::optional<content::image>(const window_record& window, int width,
                                                    int height)>
            outside;
        /// Whether what the keys or a pad chose has a frame about it (its name shows either way).
        bool outline = true;
        /// Whether the arrows walk the player's actor, where the room has one that walks (else they
        /// go from one thing to the next).
        bool arrows_walk = false;
        /// And whether keys have it jump and act on what is nearest to it.
        bool keys_play = false;
        /// The font of the room's words, one `font` gives (empty: the game's own).
        std::string words_in;
        /// Told once as the room is entered (before its script first runs), as an object is
        /// clicked or chosen (its id), and once as it is left.
        std::function<void()> entered;
        std::function<void(const std::string& object)> clicked;
        std::function<void()> left;
        /// Told last as the room is left, with its screen (none: nothing).
        std::function<void(const screen&)> done;
        /// Told as an answer of a script's choice is taken: the choice's name (or its number in
        /// the room, as words) and the answer's number.
        std::function<void(const std::string& choice, int answer)> chose;
        /// A font of the game's by name, for a box that names one (none, or null: the screen's).
        std::function<std::shared_ptr<const content::font>(std::string_view)> font;
        /// How much larger than they are cut the screen's fonts are drawn here, so that the words
        /// are as large as on the game's pages (a font a box names is drawn as it is cut).
        words_scale words;
        /// Makes the talk asked for, a species' or a name's, to be shown in the room through
        /// `presenter`, or, with none, on its own page over the room: its screen, or null with
        /// `why` (none: the game has no talks for rooms).
        std::function<std::unique_ptr<ui::screen>(
            const talk_asked& asked, std::shared_ptr<screens::talk_presenter> presenter,
            std::string& why)>
            talk;
        /// Whether the player has asked for talks as menus: on their own page, not in the room.
        std::function<bool()> talks_as_menus;
        /// Makes the trade page with the species `species` to open over the room (`r.trade`):
        /// its screen, or null with `why` (none: the game has no trade pages for rooms).
        std::function<std::unique_ptr<ui::screen>(int species, std::string& why)> trade;
        /// Makes the page that changes the pilot's looks to open over the room (`r.pilot_looks`):
        /// its screen, or null with `why`. As the player keeps a choice, `kept` is given what the
        /// pilot wears now (none: this program opens no such page).
        std::function<std::unique_ptr<ui::screen>(std::shared_ptr<std::optional<pilot_worn>> kept,
                                                  std::string& why)>
            looks;
        /// Opens the save dialog (`saving`) or the load dialog over the room: a save made from
        /// it keeps the room as `kept` (its name, arguments and state, as JSON) and resumes in it.
        /// A loaded game's first screen is put in `sink`. Null where no dialog is made (the game
        /// does not let a room be saved). None: the keys do nothing.
        /// Where a save is refused, `refusal` is given the game's words for it (empty: none).
        std::function<std::unique_ptr<ui::screen>(bool saving, const nlohmann::json& kept,
                                                  std::shared_ptr<std::unique_ptr<ui::screen>> sink,
                                                  std::string& refusal)>
            files;
        /// Whether the game may be saved in the room as it stands, for the Pause menu's Save game
        /// (none: wherever it is at rest).
        std::function<bool()> may_save;
        /// Makes the Pause menu over the room (or over a talk's page in it), which the leave key
        /// opens where the player is held in the room: it says in `asked` what was chosen as it
        /// closes. Null where the game has none (none: the key does nothing).
        std::function<std::unique_ptr<ui::screen>(std::shared_ptr<screens::pause_request> asked)>
            pause;
        /// Whether nothing of the game is under the room (a new game starts in it): the leave key,
        /// and an exit that would leave it for what is under it, open the Pause menu instead.
        bool alone = false;
        /// How many deals the game's trade pages have made all told (to count those of a page
        /// opened over the room; none: none are counted).
        std::function<std::uint64_t()> deals;
        /// Makes the room the room goes on to as it is left (an exit, `r.go_to`), to take its
        /// place: its screen, or null with `why`. `chain` is how many rooms have been gone
        /// through one after another, each from its first tick, with this one (none: a room goes
        /// on to no other, and is left).
        std::function<std::unique_ptr<ui::screen>(const going_on& next, int chain,
                                                  std::string& why)>
            go;
        /// Makes the room a script visits (`r.visit`), to open over this one: its screen, or null
        /// with `why` (none: no room is visited).
        std::function<std::unique_ptr<ui::screen>(const going_on& to, std::string& why)> visit;
        /// How many tunes the game's rooms have asked for all told, each counting its own: a room
        /// that comes back from under another plays its tune again where that one played its own.
        std::shared_ptr<std::uint64_t> tunes;
        /// What the room's script was given, as JSON (empty: an empty table), kept for a save.
        std::string arguments;
        /// With no player (`--room --answers`, the walk): the answers its choices (and a talk's
        /// offers) take at once, in order (past their end, or for an answer not shown, the
        /// default, or a talk's first offer; past their end a talk that comes back to the same
        /// offers has each taken in turn), and words a handler waits on skipped at once. None:
        /// the player answers.
        std::optional<std::vector<int>> answers;
        /// How many rooms before this one were gone through one after another, each left for
        /// the next on its first tick (0: it was entered otherwise).
        int chain = 0;
        /// The game's cinematic views and the player's choices of them: photo mode is offered
        /// where the views are and "Free camera" is on (none: no photo mode).
        std::shared_ptr<const screens::cinematic_layout> views;
        std::shared_ptr<screens::cinematic_choice> camera_choice;
        /// How strongly the room's people have what is drawn of the light about them (a player who
        /// chose no lights and particles sees none).
        people_strengths people;
        /// What gives off particles in the room, the game's lighting (its kinds of particles and
        /// how many there are; none: nothing is given off) and the player's choice of them, read
        /// at every picture (none: as a player who never chose).
        std::vector<emitter_record> emitters;
        std::shared_ptr<const supply::pack_lighting> lighting;
        std::shared_ptr<const settings::lights_choice> lights;
        /// What draws the screen, for the size a picture is saved at and whether a graphics card
        /// draws its particles (not owned; none: a pixel to a unit, and no card).
        present::presentation* presentation = nullptr;
        /// The colours a choice's menu is drawn in (the scheme of the game's other menus).
        ui::page_scheme menu_scheme{};
    };
    explicit screen(assets a);
    ~screen() override;
    screen(const screen&) = delete;
    screen& operator=(const screen&) = delete;

    std::string_view name() const override { return name_; }
    core::layout_space layout() const override { return assets_.room->setup().space; }
    bool asks_player() const override;
    void ask_to_save() override;
    ui::screen_action update(ui::screen_context& ctx) override;
    void draw(ui::screen_context& ctx) override;
    bool uses_escape() const override { return true; }
    /// Photo mode takes the mouse to move the picture with.
    bool captures_mouse() const override { return photo_ != nullptr; }
    /// Photo mode is up (the cinematic view's key): the room stands, and its picture alone, with
    /// no words or names on it, may be zoomed, moved over and saved.
    bool photo_mode() const { return photo_ != nullptr; }
    /// The part of the room's picture photo mode shows, in the room's units.
    std::optional<render::rect> photo_part() const;

    director& room() { return *assets_.room; }
    const director& room() const { return *assets_.room; }
    /// The object pointed at (-1: none), and whether the keys chose it (it then has a frame).
    int pointed() const { return pointed_; }
    bool chosen_by_keys() const { return by_keys_; }
    /// Whether a handler that blocks runs: the player's pointer and keys do nothing meanwhile.
    bool blocked() const { return assets_.script->blocking(); }
    /// Whether the room has been left (its screen goes at the update it was left in), and why it
    /// was, where its script failed (empty: it did not).
    bool over() const { return over_; }
    const std::string& failure() const { return failure_; }
    /// What the room was registered with (for tests).
    const room_options& options() const { return assets_.script->options(); }
    /// What the windows show, once the room has been drawn (for tests).
    const std::optional<std::vector<pane>>& panes() const { return panes_; }
    /// How many particles the last picture had (for tests).
    std::size_t particles_drawn() const { return particles_drawn_; }
    /// The voices the screen has playing for the room's sounds (for tests).
    std::size_t voices() const { return voices_.size(); }
    /// The talk shown in the room (null: none), and whether one is on its own page over it.
    const ui::screen* talk() const { return talk_.talk(); }
    bool talk_on_page() const { return talk_page_; }
    /// Whether the room is at a point it may be saved at: entered, no handler blocks, no choice
    /// is up, no talk, trade page or other room is up, the player's actor is not on its way to
    /// something to act on, and it is not being left.
    bool at_rest() const;
    /// A click of the player's at (`x`, `y`) of the room, made as the room next takes the player's
    /// clicks (at rest, the player's actor not on its way to act on something): `--room --clicks`.
    void queue_click(int x, int y) { clicks_.emplace_back(x, y); }
    /// Acts on the object `index` as the keys do (walking the player's actor to it first): the
    /// walk. Whether it could (the room at rest, the object pointed at).
    bool act_on(int index);
    /// Whether the room waits for the player: at rest, with nothing to act on as the player's
    /// actor arrives and no click queued.
    bool waits_for_player() const { return at_rest() && pending_act_ < 0 && clicks_.empty(); }
    /// The choices answered with no player, in order: the answer taken and those shown (their
    /// numbers, from 1).
    struct choice_met {
        int taken = 0;
        std::vector<int> shown;
        std::vector<std::string> words; ///< the words of those shown
    };
    const std::vector<choice_met>& choices_met() const { return met_; }
    /// The objects acted on whose `walk_to` the player's actor ended short of (their ids).
    const std::vector<std::string>& short_of() const { return short_of_; }
    /// Whether a save key pressed while the room was not at rest waits for it to be.
    bool save_held() const { return save_held_; }
    /// What a saved game keeps of the room as it stands: its name, arguments and state.
    nlohmann::json kept() const;
    /// The look and the place of the words `said`, and of the strip of the choice up, as they are
    /// drawn with `font` (for tests).
    ui::words_box_look speech_look(const render::renderer& r, const content::font& font,
                                   const ui::theme& colours, const line& said) const;
    ui::placed_answers strip_placed(const ui::screen_context& ctx, const choice_up& up) const;
    /// The object to be acted on as the player's actor arrives (-1: none).
    int pending_act() const { return pending_act_; }
    /// Where keys play the player's actor: the thing that is shown to be what the key for the
    /// nearest acts on (-1: none is near, the player is asked or told something, or the actor is on
    /// its way to one).
    int near_shown() const;
    /// The answer chosen in the strip (from 0).
    int strip_chosen() const { return strip_.selected(); }
    /// The menu of the choice that is up, as it is drawn (none: no choice is up).
    std::optional<ui::placed_answers> strip_drawn(const ui::screen_context& ctx) const;
    /// The page the words of that number show (from 0; for tests).
    int words_page(std::int64_t id) const {
        const auto at = pages_.find(id);
        return at == pages_.end() ? 0 : at->second.page();
    }

private:
    /// What photo mode holds. The room is a flat painting: the camera is a part of it, of the
    /// room's shape, `zoom` percent close, about (`x`, `y`) in 256ths of a unit.
    struct photo_state {
        int zoom = 100;
        std::int64_t x = 0, y = 0;
        int zoom_held = 0;
        content::image whole; ///< the room's picture, made at the first drawing
        /// The part of it last drawn, and what it was made for: made again when that changes.
        content::image shown;
        render::rect shown_part{};
        int shown_per_unit = 0;
    };
    std::unique_ptr<photo_state> photo_;
    screens::view_banner photo_banner_;
    bool picture_only_ = false; ///< it is drawn for photo mode, or behind a page: no words
    ui::screen_action photo_update(ui::screen_context& ctx);
    void draw_photo(ui::screen_context& ctx);
    /// The room's picture alone, `per_unit` pixels to a unit.
    content::image room_picture(ui::screen_context& ctx, int per_unit);
    int shown_per_unit() const;
    /// What each sprite's figure measures, by the sprite, as each is first asked for.
    std::map<std::shared_ptr<const animation::sprite_sheet>, figure_shape> figures_;
    const figure_shape& figure_of(const director::object& o);
    /// The pictures of those that are 3D models, and how they are painted for `r` now: as the
    /// backdrop is, where the room does not say (the palette they are in is put in `colours`).
    live_pictures live_;
    live_look live_look_for(const render::renderer& r, content::palette& colours) const;
    /// The shadows as they were last drawn, by their object.
    struct kept_shadow {
        shadow_size size;
        int strength = 0, per_unit = 0;
        content::image picture;
    };
    std::map<int, kept_shadow> shadows_;
    /// How strong the shadow drawn at the feet of the object `index` is (0: it has none).
    int shadow_at(int index);
    void draw_shadow(render::renderer& r, int index, int strength);
    /// The light of the room's lamps on the object `index`, as they burn now.
    screens::sprite_light light_at(int index);
    /// Whether the player has chosen no lights and particles.
    bool lights_off() const;
    /// Of the things drawn, in their order: the objects whose shadows are drawn before each.
    std::vector<std::vector<int>> shadows_among(const render::renderer& r,
                                                const std::vector<drawn>& things);
    /// The emitters by their depth lines, and what their particles are drawn on.
    std::vector<emitter_group> emitters_;
    render::mesh_layer particle_layer_;
    std::size_t particles_drawn_ = 0;
    /// The pixels to a unit of the picture made for photo mode (0: none is being made).
    int picture_per_unit_ = 0;
    /// How many particles the picture being drawn has; none where they are off.
    std::optional<particle_amount> particles_wanted() const;
    void draw_particles(render::renderer& r, const emitter_group& group,
                        const particle_amount& amount);
    ui::screen_action finish(ui::screen_context& ctx);
    void play_sounds(ui::screen_context& ctx);
    void stop_voices(audio::cue_player* sound);
    /// Points at what is under (`x`, `y`), as the pointer does.
    void point_under(int x, int y);
    /// The player's pointer and keys, with no handler blocking.
    void point(ui::screen_context& ctx);
    /// Tells the script of the keys it listens for (`room_script::keys`), after the room's own.
    void hear_keys(const ui::screen_context& ctx);
    /// The line naming the control that skips the room, where it gives one.
    void draw_foot_hint(ui::screen_context& ctx) const;
    /// Acts on the object `index`: where the player's actor walks to it first, it is sent there
    /// (and the object acted on as it arrives); else its `on_click` runs.
    void act(int index);
    /// The object `index` is acted on: its `on_click` runs.
    void act_now(int index);
    /// The player's actor that clicks walk: shown, in a room with walkable areas (-1: none).
    int walking_player() const;
    /// The arrows held walk the player's actor (`assets::arrows_walk`): whether they are the
    /// actor's now, and so go through no things.
    bool walk_by_arrows(const ui::screen_context& ctx);
    /// The thing pointed at nearest to the player's actor (-1: nothing is pointed at, or no actor
    /// walks).
    int nearest_thing() const;
    /// Where keys play the player's actor: the thing near by that the key for the nearest acts on
    /// now (-1: none is near, or the keys are not the actor's).
    int near_thing() const;
    /// Draws the name of the object over it, after the key that acts on it (`with_key`), and a
    /// frame about it (`framed`) where the room has one.
    void draw_name(ui::screen_context& ctx, int index, bool framed, bool with_key) const;
    /// The key or the button of `action`, in words: a pad's where that was used last (empty: it
    /// has none).
    static std::string key_words(const ui::screen_context& ctx, const char* action);
    /// The player's actor is sent to (`x`, `y`) of the room, where the room has one that walks.
    void walk_player(int x, int y);
    /// The walk to an object to act on has ended: it is acted on, unless the walk was stopped.
    void arrive();
    /// A walk to act on an object is let go (its end, kept for it, taken).
    void drop_pending();
    bool failed(room_script::state s);
    /// The player at a choice: the pointer, the keys and a pad.
    void answer_choice(ui::screen_context& ctx);
    /// The wheel and a click on the pages of the words up; whether they turned one.
    bool point_at_pages(ui::screen_context& ctx);
    /// Turns the words up (only those the speech-skip key ends, if `skippable`) to their next page;
    /// false where each shows its last.
    bool next_page(ui::screen_context& ctx, bool skippable);
    /// The answers of the choice up in the strip, put afresh as a new one comes up.
    void show_choice();
    /// Starts the talk a script asked for: in the room, or on its own page (put in `page`).
    bool start_talk(ui::screen_context& ctx, const talk_asked& asked,
                    std::unique_ptr<ui::screen>& page);
    /// The talk shown in the room has ended (or is dropped): what it said goes, and its thread
    /// goes on.
    void end_talk();
    const content::font& font_of(const content::font& own, const std::string& name) const;
    /// The screen's font, or its small one, at the size of this room's words (`assets::words`).
    const content::font& words_font(const ui::screen_context& ctx, bool small = false) const;
    /// The game's own, as large as on its default pages (what `words_font` is where the room names
    /// none).
    const content::font& game_font(const ui::screen_context& ctx, bool small = false) const;
    /// Those two fonts enlarged, made as each is first drawn (none: not enlarged).
    mutable std::array<std::optional<content::font>, 2> enlarged_;
    /// The measures of the boxes for `font`, from the default talk page's.
    struct box_base {
        int text = 9, row = 10, margin = 6, pad = 4, button_h = 14, step = 16;
    };
    box_base base_of(const content::font& font) const;

    assets assets_;
    std::string name_;
    bool begun_ = false, over_ = false;
    std::string failure_;
    int pending_act_ = -1;          ///< the object acted on as the player's actor arrives
    std::int64_t pending_walk_ = 0; ///< and the walk there
    /// The backdrop's pixels of each walk-behind, and where they are drawn.
    struct cut {
        content::image picture;
        int x = 0, y = 0;
    };
    std::vector<cut> behinds_;
    /// A backdrop in full colour, and the walk-behinds cut from it, as one kind of renderer draws
    /// them.
    struct made_ready {
        content::palette colours; ///< the palette they were made for
        content::image backdrop;
        std::vector<content::image> behinds;
    };
    /// Those for `r`, whose palette is the room's; null where what the room has is drawn as it is.
    /// (The game's renderer and photo mode's may be of the two kinds, and each has its own.)
    const made_ready* ready_for(const render::renderer& r);
    std::optional<made_ready> ready_full_, ready_entries_;
    bool half_clear_ = false; ///< a pixel of the full-colour backdrop is neither clear nor opaque
    /// What the windows show, taken as the room is first drawn and kept until it is left (none
    /// yet: not taken).
    std::optional<std::vector<pane>> panes_;
    void look_out();
    int pointed_ = -1;
    bool by_keys_ = false;
    /// The arrows held since before the actor was sent to what is nearest walk it nowhere yet.
    bool arrows_wait_ = false;
    std::map<std::int64_t, audio::voice_id> voices_;
    audio::cue_player* sound_ = nullptr;
    std::optional<content::palette> found_palette_;
    std::map<std::int64_t, ui::words_box> pages_; ///< the page each line of words shows
    /// A line of words as measured and wrapped, once: its box's look (but its place), its size,
    /// its lines and its pages.
    struct shaped {
        ui::words_box_look look;
        int w = 1, h = 1, pages = 1;
        std::vector<std::string> lines;
    };
    mutable std::map<std::int64_t, shaped> shapes_;
    const shaped& shape_of(const render::renderer& r, const content::font& font,
                           const ui::theme& colours, const line& said) const;
    ui::answer_list strip_;
    ui::scheme_finder scheme_;
    /// Puts the colours the room's words are in that are no entries in some that nothing in the
    /// room is drawn in (`places_now_`: null where there is no such colour).
    void place_colours(render::renderer& r);
    /// The entry `colour` is drawn in.
    int entry_of(int colour) const { return places_now_ ? places_now_->entry(colour) : colour; }
    ui::kept_places places_;
    ui::colour_places* places_now_ = nullptr;
    std::map<std::shared_ptr<const animation::sprite_sheet>, std::bitset<256>> sheet_entries_;
    std::optional<std::bitset<256>> backdrop_entries_; ///< and those of the windows' views
    /// Where in the room's width the menu of the choice `strip_stood_` stands: clear of who speaks.
    mutable ui::box_align strip_stands_ = ui::box_align::centre;
    mutable int strip_widest_ = 0; ///< and how wide it may grow there
    mutable int strip_stood_ = 0;
    /// Whether the small line at the foot of the room is up.
    bool foot_hint_shown() const;
    /// Whether the leave key keeps the player in the room: held there, or nothing is under it.
    bool kept_in() const;
    /// The Pause menu over the room (nothing where the game has none).
    ui::screen_action open_pause();
    /// The font of that line, and how far down the room it stands.
    const content::font& foot_hint_font(const ui::screen_context& ctx) const;
    int foot_hint_top(const ui::screen_context& ctx) const;
    int strip_shown_ = 0; ///< the serial of the choice whose answers are in the strip
    mutable std::map<std::string, std::shared_ptr<const content::font>, std::less<>> fonts_;
    class presenter;
    std::shared_ptr<presenter> presenter_;
    screens::talk_host talk_;
    std::uint64_t talk_serial_ = 0;
    bool talk_page_ = false; ///< a talk is on its own page over the room
    std::vector<std::pair<int, int>> clicks_;
    std::vector<choice_met> met_;
    std::size_t answers_used_ = 0;
    std::vector<std::string> short_of_;
    /// With no player: the choice up answered at once.
    void answer_alone();
    /// A click at (`x`, `y`): on what is there, else the floor.
    void click_at(int x, int y);
    /// What the Pause menu opened over the room is asked (null: none was).
    std::shared_ptr<screens::pause_request> paused_;
    /// An exit out of a room with nothing under it was taken: the Pause menu opens next.
    bool pause_asked_ = false;
    /// The save and load keys: a save waits for the room to be at rest.
    bool save_held_ = false;
    std::int64_t refused_ = 0; ///< the caption that says a save was refused (0: none)
    std::shared_ptr<std::unique_ptr<ui::screen>> loaded_ =
        std::make_shared<std::unique_ptr<ui::screen>>();
    /// The keys' dialog to put over the room, or the game loaded (none: neither).
    std::optional<ui::screen_action> file_keys(ui::screen_context& ctx);
    /// The page of the pilot's looks a script asked for is open over the room: its serial, and
    /// what the pilot wears once the player has kept a choice.
    bool looks_page_ = false;
    std::uint64_t looks_serial_ = 0;
    std::shared_ptr<std::optional<pilot_worn>> looks_kept_;
    /// Opens that page (put in `page`); false where it cannot be.
    bool start_looks(std::uint64_t serial, std::unique_ptr<ui::screen>& page);
    /// The trade page a script asked for is open over the room: its serial, its trader and the
    /// deals made all told as it opened.
    bool trade_page_ = false;
    std::uint64_t trade_serial_ = 0;
    int trader_ = -1;
    std::uint64_t deals_before_ = 0;
    /// Opens the trade page a script asked for (put in `page`); false where it cannot be.
    bool start_trade(const trade_asked& asked, std::unique_ptr<ui::screen>& page);
    /// The room a script visits is open over this one: its serial (0: none is).
    std::uint64_t visit_serial_ = 0;
    /// Opens it (put in `page`); false where it cannot be.
    bool start_visit(const visit_asked& asked, std::unique_ptr<ui::screen>& page);
    /// Plays a tune (or "stop", or silence) for the room.
    void play_tune(ui::screen_context& ctx, std::string_view cue);
    /// The last tune the room asked for (empty: it kept what it found), and how many the rooms had
    /// asked for as a page opened over it (none: none has).
    std::string tune_;
    std::optional<std::uint64_t> tunes_before_;
};

} // namespace starspeed::games::room
