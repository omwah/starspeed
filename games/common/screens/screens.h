#pragma once

#include "audio/mixer.h"
#include "content/content.h"
#include "core/words.h"
#include "engine/settings/settings.h"
#include "formats/original/bin.h"
#include "formats/original/dialog_bin.h"
#include "formats/original/model.h"
#include "games/common/audio/cue_names.h"
#include "games/common/combat/enemy_species.h"
#include "games/common/combat/fight_effects.h"
#include "games/common/combat/fight_outcome.h"
#include "games/common/combat/fight_sim.h"
#include "games/common/combat/fight_world.h"
#include "games/common/combat/ship_model.h"
#include "games/common/combat/ship_systems.h"
#include "games/common/controls/flight_controls.h"
#include "games/common/dialog/dialog.h"
#include "games/common/flight/attitude.h"
#include "games/common/flight/motion.h"
#include "games/common/flight/palette_cycle.h"
#include "games/common/flight/radar.h"
#include "games/common/flight/sky.h"
#include "games/common/flight/starfield.h"
#include "games/common/present/presentation.h"
#include "games/common/screens/animated_scene.h"
#include "games/common/screens/cinematic_layout.h"
#include "games/common/screens/cockpit_compositor.h"
#include "games/common/screens/cockpit_instruments.h"
#include "games/common/screens/cockpit_layout.h"
#include "games/common/screens/cockpit_parts.h"
#include "games/common/screens/default_pages.h"
#include "games/common/screens/fight_view_shapes.h"
#include "games/common/screens/file_keys.h"
#include "games/common/screens/instruments.h"
#include "games/common/screens/live_call.h"
#include "games/common/screens/model_order.h"
#include "games/common/screens/page_draw.h"
#include "games/common/screens/scenery_bodies.h"
#include "games/common/screens/sprite_draw.h"
#include "games/common/screens/system_view_layout.h"
#include "games/common/screens/talk_layout.h"
#include "games/common/screens/talk_presenter.h"
#include "games/common/screens/trade_extras.h"
#include "games/common/screens/trade_lines.h"
#include "games/common/supply/fight_words.h"
#include "games/common/supply/lighting.h"
#include "games/common/supply/screen_words.h"
#include "games/common/survey/survey.h"
#include "games/common/trade/trade.h"
#include "games/common/trade/trade_components.h"
#include "games/common/ui/colour_places.h"
#include "games/common/ui/control_schemes.h"
#include "games/common/ui/screen.h"
#include "games/common/ui/scroll_bar.h"

#include <array>
#include <bitset>
#include <entt/entt.hpp>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace starspeed::games {
struct star_system_info;
}

namespace starspeed::games::screens {

struct blow_art;

using ui::screen;
using ui::screen_action;
using ui::screen_context;

/// What the screens need from the game: the world and its text.
struct environment {
    entt::registry& world;
    const content::string_table& strings;
};

/// The name of a species by its number (0 none, 1 the player's people, 2.. the aliens), from the
/// string table's `species.name` entries; a placeholder if unknown.
std::string species_name(const content::string_table& strings, int species);
/// What a held ship is told when asked to leave another way: `line` with `%s` in it replaced by
/// the key that undocks. With no key bound, the sentence that would name it is left out.
std::string undock_first_line(std::string line, const std::string& control);

/// A title screen: an optional backdrop, a heading, and a list of entries.
class title_screen final : public screen {
public:
    struct entry {
        std::string label;
        bool enabled = true;
        std::function<screen_action()> action;
    };
    /// @param scene if given, it is the backdrop instead of `backdrop`, and it is animated
    /// (Set by whoever builds it: the games' front pages are not one screen.)
    std::string_view name() const override { return name_; }
    void set_name(std::string name) { name_ = std::move(name); }

    title_screen(std::string heading, std::vector<entry> entries,
                 std::shared_ptr<const content::image> backdrop = nullptr,
                 std::shared_ptr<animated_scene> scene = nullptr);

    screen_action update(screen_context& ctx) override;
    void draw(screen_context& ctx) override;

private:
    std::string name_ = "title";
    std::string heading_;
    std::vector<entry> entries_;
    ui::menu menu_;
    std::shared_ptr<const content::image> backdrop_;
    std::shared_ptr<animated_scene> scene_;
    int ticks_ = 0;
};

/// A message over a black screen that waits for a key or runs out: each way leaves for the screen
/// its callback makes (or just leaves, if it makes none).
class alert_screen final : public screen {
public:
    std::string_view name() const override { return "alert"; }
    using next_fn = std::function<std::unique_ptr<screen>()>;
    alert_screen(std::string text, int ticks, next_fn on_key, next_fn on_timeout);
    screen_action update(screen_context& ctx) override;
    void draw(screen_context& ctx) override;
    const std::string& text() const { return text_; }

private:
    std::string text_;
    int ticks_;
    next_fn on_key_, on_timeout_;
};

/// One system: its owner, what is in orbit, and what the player can do there.
class system_screen final : public screen {
public:
    std::string_view name() const override { return "system_view"; }
    /// Makes the conversation screen for a species, or null if that species has nobody to talk to
    /// yet.
    using talk_factory = std::function<std::unique_ptr<screen>(int species)>;
    /// Makes the trading screen for a species, or null if that species does not trade.
    using trade_factory = std::function<std::unique_ptr<screen>(int species)>;
    /// Makes the ship viewer, or null if there are no models.
    using ship_factory = std::function<std::unique_ptr<screen>()>;
    /// Makes the screen that flying leaves this page for, or null (the page then keeps `flight`'s
    /// screen over itself, as the original games do).
    using leave_factory = std::function<std::unique_ptr<screen>()>;
    /// Makes the fight with `species` at this system (opened by its conversation), or null.
    using fight_factory = std::function<std::unique_ptr<screen>(int species, entt::entity system)>;
    system_screen(environment env, entt::entity system, talk_factory talk,
                  trade_factory trade = nullptr, ship_factory ships = nullptr,
                  ship_factory flight = nullptr, fight_factory fight = nullptr);
    /// Adds a line of the game's own above the one that leaves: its words, and what choosing it
    /// puts over the page (null: nothing). It is shown with the facts of the system, so not where
    /// the layout hides a system not yet visited.
    void add_line(std::string words, std::function<std::unique_ptr<screen>()> open);
    /// What mines a deposit, in place of `survey::mine_into`.
    using miner = std::function<survey::mine_result(survey::mining_hold&, survey::mining_site&,
                                                    trade::holdings*)>;
    void set_miner(miner by) { miner_ = std::move(by); }
    /// Flying takes the page's place with the screen `leave` makes, when it makes one.
    void set_fly_leaves(leave_factory leave) { leave_ = std::move(leave); }
    /// Lets the keys of the save and load dialog work on the page.
    void set_file_dialog(file_keys::opener open, std::string refusal = {}) {
        file_keys_.set(std::move(open), std::move(refusal));
    }
    /// The pods a ship that has mined nothing yet has (the game's own; the original games' three).
    void set_starting_pods(int pods) { starting_pods_ = pods; }
    /// The scan just made at this system was refused by its people (the page says so where the
    /// deposits would be, if its layout hides what is not scanned).
    void set_scan_refused(bool refused) { scan_refused_ = refused; }
    /// The game's own kinds of deposit: what one pod of each gives the hold (an item's number, or
    /// -1 for nothing). Without this the screen has the original games' five kinds, which yield
    /// the hold's resources of the same number.
    void set_deposit_yields(std::vector<int> items) {
        deposit_yields_ = std::move(items);
        own_kinds_ = true;
    }
    /// Called when a deposit of this type has been mined here.
    void set_mined(std::function<void(int type)> mined) { mined_ = std::move(mined); }
    /// Lays the page out by `layout` (the original games' by default).
    void set_layout(const system_view_layout& layout);
    const system_view_layout& layout_record() const { return layout_; }
    /// The picture of this system, drawn where the layout's `picture` puts it (null: none).
    void set_picture(std::shared_ptr<const content::image> picture) {
        picture_ = std::move(picture);
    }
    const content::image* picture() const { return picture_.get(); }
    /// The colours of the page's palette, for a picture that brings none.
    void set_colours(const content::palette& colours) { colours_ = colours; }
    /// What the game says of this system, drawn where the layout's `description` puts it,
    /// word-wrapped (empty: nothing).
    void set_description(std::string text) { description_ = std::move(text); }
    const std::string& description() const { return description_; }
    /// The page's words; each one left empty (or beyond its list) is the original games' own. Set
    /// before the page is first drawn (the menu's lines are made from them).
    void set_words(const supply::system_page_words& words);
    /// The fuel aboard, told where the layout's `fuel` puts it (a layout without one tells none):
    /// `words` and then what `aboard` says, asked each time the page is drawn.
    void set_fuel_aboard(std::string words, std::function<int()> aboard) {
        fuel_words_ = std::move(words);
        fuel_aboard_ = std::move(aboard);
    }
    /// Makes it a pack's default page, in the space of `metrics`: the system's picture (a planet
    /// where it has none), what is known of it and the menu's lines as buttons, all framed. It
    /// leaves out what the game does not have. Set before the page's words and pictures.
    void set_default_page(const default_metrics& metrics);
    /// The colours the default page is in (the scheme of the game's other menus).
    void set_menu_scheme(ui::page_scheme scheme);
    /// The default page's controls: the lines of its menu are "menu/menu:<n>", from 0, and those of
    /// what is known, where they scroll, "facts/fact:<n>". Null for a page laid out by a record.
    const ui::control_set* controls() const;
    /// What mining last said (empty before any mining).
    const std::string& message() const { return status_; }
    /// The menu's line the cursor is on, from 0.
    int chosen_line() const { return menu_.selected(); }
    /// What the line the cursor is on is: 0 talk, 1 trade, 2 mine, 3 fly, 4 ship, 5 leave, 6 and
    /// up the lines added, in the order they were (-1: none).
    int chosen_action() const {
        const auto at = static_cast<std::size_t>(std::max(0, menu_.selected()));
        return at < lines_.size() ? lines_[at] : -1;
    }

    /// Whether the game has mining, which a layout that hides what cannot apply (`hide_closed`)
    /// needs to know; true by default. A system the ship is not at keeps its mining line, dimmed.
    void set_mining_offered(bool offered) {
        mining_offered_ = offered;
        make_menu();
        menu_.select(first_line());
    }

    /// The space of its layout record.
    core::layout_space layout() const override { return layout_.space; }
    /// What a script asks for is opened over the page as a page is: it holds nothing of its own
    /// that one could leave behind (what it opens, it opens over itself or in its place).
    bool takes_requests() const override { return true; }
    void ask_to_save() override { file_keys_.ask_to_save(name(), system_); }
    screen_action update(screen_context& ctx) override;
    void draw(screen_context& ctx) override;

private:
    bool mining_offered_ = true;
    system_view_layout layout_ = original_system_view_layout();
    ui::kept_places places_; ///< of the layout's colours that are no entries
    // The default page (default_system_page.cpp).
    struct pack_page;
    std::shared_ptr<pack_page> page_; ///< (none on another page)
    /// What is known of the system: what each fact is, and what it is here.
    std::vector<std::pair<std::string, std::string>> facts_told() const;
    void lay_out(const render::renderer& r, const content::font& font);
    ui::control_skin page_skin() const;
    ui::menu::result handle_page(screen_context& ctx);
    void draw_page(screen_context& ctx);
    void draw_menu_button(const ui::control_paint& on, const std::string& label, int what);
    /// The page's body font: the large one, or the small one of the cockpit's messages.
    const content::font& body_font(const screen_context& ctx) const {
        return layout_.font == system_view_layout::body_font::small && ctx.cockpit_font
                   ? *ctx.cockpit_font
                   : ctx.font;
    }
    environment env_;
    entt::entity system_;
    talk_factory talk_;
    trade_factory trade_;
    ship_factory ships_, flight_;
    leave_factory leave_;
    file_keys file_keys_;
    std::vector<int> lines_; ///< what each menu line is: 0 talk, 1 trade, 2 mine, 3 fly, 4 ship, 5
                             ///< leave, 6+ added
    /// The lines added (`add_line`): their words, and what each puts over the page.
    std::vector<std::pair<std::string, std::function<std::unique_ptr<screen>()>>> added_;
    fight_factory fight_;
    miner miner_;
    int starting_pods_ = survey::starting_pods;
    std::vector<int> deposit_yields_;
    bool own_kinds_ = false;
    std::function<void(int type)> mined_;
    bool talked_ = false; ///< a conversation was opened from here (its end may open hostilities)
    ui::menu menu_;
    bool can_talk_ = false, can_trade_ = false, can_mine_ = false;
    bool scan_refused_ = false;
    int owner_ = 0;
    std::string status_;
    supply::system_page_words words_;
    std::shared_ptr<const content::image> picture_;
    std::optional<content::palette> colours_;
    kept_pictures kept_picture_;
    std::string description_;
    std::string fuel_words_;
    std::function<int()> fuel_aboard_;
    /// The word at `index` of `list`, or `fallback` where the list has none or it is empty.
    static std::string word(const std::vector<std::string>& list, std::size_t index,
                            std::string_view fallback);
    /// What a species is called as the owner of this page's system.
    std::string owner_name(int species) const;
    /// The menu's lines, from the words and what can be done here.
    void make_menu();
    /// Whether the page shows this system's facts and offers its talk, trade and mining: a layout
    /// that hides what the ship has not been to hides it until the ship has arrived.
    bool surveyed() const;
    /// Whether the deposits are shown and mined: always, unless the layout hides what is not
    /// scanned and the system has not been (the system's third trailer byte is set by a scan).
    bool scanned() const;
    /// Whether line `what` (0 talk, 1 trade, 2 mine) is open now.
    bool open(int what) const;
    /// The line the cursor starts on.
    int first_line() const;
    entt::entity player() const;
    void mine_next_deposit();
    /// The line of the menu the pointer's places hold (`x`, `y` in units) of the page, if any.
    std::optional<int> line_under(int x, int y, int line_height) const;
};

/// A shade `w` by `h` that is clear at its top and reaches `alpha` two fifths of the way down: what
/// captions are written over.
content::image soft_shade(int w, int h, int alpha);

/// Draws `colour` over `area`, of which `alpha` (0 to 255) shows: a fade to it or from it.
void veil(render::renderer& r, const render::rect& area, content::rgb colour, int alpha);

/// A conversation run from a scripted state machine over a species' dialogue file: the alien's
/// words and the option labels are read from the file; the graph decides what each option does.
class conversation_screen final : public screen {
public:
    std::string_view name() const override { return "talk"; }
    /// The game's random numbers, which a home world's flickering is drawn from.
    void draw_from(core::shared_rng chance) { chance_ = std::move(chance); }
    /// Called when the conversation runs a named action; it may return a screen to open (the trade
    /// table, say), which is pushed once the current choice has been handled.
    using action_handler = std::function<std::unique_ptr<screen>(
        const std::string& action, std::map<std::string, std::int64_t>& variables)>;

    /// `texts`: the variables that hold text (null: the talk keeps its own, which begin empty).
    conversation_screen(std::shared_ptr<const dialog::conversation> conversation,
                        std::shared_ptr<const formats::dialog_bin> bin,
                        std::map<std::string, std::int64_t>& variables, std::string speaker,
                        action_handler actions, text_map* texts = nullptr,
                        dialog::answers_fn answers = nullptr);

    screen_action update(screen_context& ctx) override;
    void draw(screen_context& ctx) override;

    const dialog::conversation_runner& runner() const { return runner_; }
    /// Chooses option `n` as if it were picked (for scripts and tests; it takes effect as a choice
    /// does).
    void pick(std::size_t n) { picked_ = static_cast<int>(n); }
    /// The words of the offers the talk shows now: the left-hand list, then the buttons (for
    /// tests).
    std::vector<std::string> offers() const;
    /// Sets a variable of the species' animation script (for tests).
    void set_pan_variable(int i, int v);
    /// A node that goes on by itself stays as it is (for a tool that draws one).
    void hold_still() { held_still_ = true; }
    /// Goes to a state of the conversation (for scripts and tests).
    void jump(const std::string& id);
    /// Puts the talk at the state `id` as a loaded game has it (see `conversation_runner::resume`),
    /// showing it as a talk's first node. False if the conversation has no such state to rest at.
    bool restore(const std::string& id, std::string previous);
    /// The words shown now have been told already (a talk a saved game opens again: the saved game
    /// holds what was told before), and are not told as the talk shows them.
    void words_told() { untold_ = false; }
    /// Lets the keys of the save and load dialog work in the talk (not while a choice is on its
    /// way).
    void set_file_dialog(file_keys::opener open, std::string refusal = {}) {
        file_keys_.set(std::move(open), std::move(refusal));
    }
    const dialog::conversation& script() const { return *conversation_; }

    /// The tune that plays through the conversation (a sound effect of the original), and the one
    /// that stops it when the conversation is left; 0 for none.
    void set_tunes(int during, int after) { tune_ = during, tune_after_ = after; }
    /// The talk is held in person, on a page of its own over the room it is in (a player's "Talks
    /// as menus"): a captioned page then has no call's bezel, name or signal light.
    void set_in_person() { in_person_ = true; }
    /// What the key that leaves a room opens over the talk's page (the Pause menu, where the room
    /// under it may not be left): none, and the key does nothing.
    void set_leave_page(std::function<std::unique_ptr<screen>()> page) {
        leave_page_ = std::move(page);
    }
    /// What the node's "%s" is set to (asked with the node's number; empty for none).
    void set_insert(std::function<std::string(int node)> insert) {
        insert_ = std::move(insert);
        rebuild_menu();
    }

    /// Keeps the variables and the ship in step: called before a choice is taken and after it (with
    /// `true`).
    void set_sync(std::function<void(bool after)> sync) { sync_ = std::move(sync); }
    /// The pilot's name, which the talk's words write as "{pilot}" (none: the game has no pilot,
    /// and the words stand as they are). Asked for as the words are shown.
    void set_pilot_name(std::function<std::string()> name) { pilot_name_ = std::move(name); }
    /// The name of who speaks now: the one talked to, or the speaker the state names, by the name
    /// the conversation gives it (its id where it gives none).
    std::string speaker_now() const;
    /// Runs once, as the talk is over and the screen is left.
    void set_ended(std::function<void()> ended) { ended_ = std::move(ended); }
    /// What follows the talk when it is left: the screen to put in its place, or null to go back as
    /// usual.
    void set_after(std::function<std::unique_ptr<screen>()> after) { after_ = std::move(after); }
    /// What the talk puts over itself as it goes on (a 3D scene an action asked for): asked at
    /// each update, the talk's opening and its last choice included, until it gives none; the
    /// talk goes on as the page is left.
    void set_pages_over(std::function<std::unique_ptr<screen>()> over) {
        pages_over_ = std::move(over);
    }
    /// What a talk that ends in a page of its own (an action's, such as the trading page) puts in
    /// its place, given that page (none: the page itself).
    void set_ends_in_page(std::function<std::unique_ptr<screen>(std::unique_ptr<screen>)> ends) {
        ends_in_page_ = std::move(ends);
    }

    /// The words a talk shows (see `hooks::talk_said`).
    struct shown_words {
        std::string state;
        int node = -1;
        std::string text;
        std::vector<std::string> words;
    };
    /// A choice as it is taken (see `hooks::talk_chose`).
    struct taken_choice {
        std::string state;
        int option = 0;
        int text_id = -1;
        std::string text;
    };
    /// Who is told what the talk shows and takes. The words are put together only when
    /// `hears_words` (for `said`) or `hears_choices` (for `chose`) says someone listens. The first
    /// words are told at the screen's first update.
    struct observer {
        std::function<bool()> hears_words, hears_choices;
        std::function<void(shown_words)> said;
        std::function<void(taken_choice)> chose;
        /// Told the state the talk is at, as each of its updates begins and after each choice
        /// (none: not told).
        std::function<void(const std::string& state)> at_state = {};
    };
    void set_observer(observer who) { observer_ = std::move(who); }

    /// What the original's translator display is drawn from: the scene (a terrain picture with the
    /// species' animation over it, which carries the panel too), the sprites of the buttons, and
    /// the two fonts.
    struct translator {
        std::shared_ptr<const content::image> backdrop, buttons;
        std::shared_ptr<const formats::pan_file> pan;
        content::font text_font, label_font;
        /// Where the parts are, the panel's places and where each key leads from a place.
        talk_layout layout;
        /// The variable of the species' record that, when set, takes the FIGHT button away.
        std::string fight_flag;
        /// The number of the terrain whose colours turn (the layout's `terrains`).
        int terrain = 0;
        /// The words are set in the middle of the window (the original does it for two of the
        /// species).
        bool centred = false;
        /// Runs of the picture's own colours shown in other places (one species colours its picture
        /// so).
        std::vector<dialog::colour_run> recolour;
        /// The talk is a call between ships, not with a place: the offers to trade are left out
        /// (a game that gives such talks a terrain of their own sets it).
        bool ship_talk = false;
        /// The speaker, where it is a sprite (the scene's animation then has no actors of its own,
        /// only the sprite's colours): drawn over the scene, talking while a node's words are said.
        std::shared_ptr<const animation::sprite_speaker> sprite;
        /// What moves in the terrain (a fire, water): sprites over it, under the speaker.
        std::vector<animation::placed_sprite> terrain_sprites{};
    };
    /// `terrain` is the system's record byte that chose the picture.
    void set_translator(translator t, int terrain);
    /// Whether the original's translator display is what is drawn.
    bool has_translator() const { return tr_.has_value() && scene_ != nullptr; }
    /// The translator the talk is shown in, if it has one (for tests).
    const translator* shown_translator() const { return tr_ ? &*tr_ : nullptr; }
    /// The translator's space (its layout's), or the plain conversation's 320 by 200.
    core::layout_space layout() const override {
        if (has_translator())
            return tr_->layout.space;
        return metrics_ ? metrics_->space : core::layout_space{};
    }
    /// Lays the plain conversation (the page shown where the game gives no translator) out by
    /// `metrics`, a pack's frame and font: the words in a frame, the choices in another that
    /// scrolls where they are many, and a line of keys. Up, down and the choosing key choose; left
    /// and right turn the pages of words that do not fit.
    void set_page_metrics(const default_metrics& metrics) { metrics_ = metrics; }
    /// The colours that page's replies are drawn in (the scheme of the game's other menus).
    void set_menu_scheme(ui::page_scheme scheme) { scheme_ = ui::scheme_finder(std::move(scheme)); }
    /// The picture of the speaker (or of the place), drawn in the plain page's scene frame; none:
    /// the frame holds the speaker's name.
    void set_scene_picture(std::shared_ptr<const content::image> picture) {
        scene_picture_ = std::move(picture);
        scene_kept_.clear();
    }
    const content::image* scene_picture() const { return scene_picture_.get(); }
    /// The speaker, where it is a sprite or a 3D model: drawn in the plain page's scene frame (in
    /// place of the picture), fitted to it; it talks while a node's words are said. (A translator's
    /// sprite is its own: see `translator::sprite`.)
    void set_scene_sprite(std::shared_ptr<const animation::sprite_speaker> speaker) {
        speaker_view_ =
            speaker ? std::make_unique<sprite_speaker_view>(std::move(speaker)) : nullptr;
    }
    /// The speaker that is a sprite, as it plays (null for none).
    const sprite_speaker_view* speaker_sprite() const { return speaker_view_.get(); }
    /// The page the plain page's words show, from 0.
    int words_page() const { return words_.page(); }
    /// The reply the cursor is on, from 0.
    int chosen_reply() const { return answers_.selected(); }
    /// A line of what the talk has said and been answered, for its review.
    struct heard {
        bool reply = false; ///< the player's choice; else the speaker's words
        std::string text;
        std::string who{}; ///< who said it (empty: the one talked to)
        friend bool operator==(const heard&, const heard&) = default;
    };
    /// What has been said and answered since the talk was opened (kept where the layout shows
    /// captions; a saved game does not hold it).
    const std::vector<heard>& transcript() const { return transcript_; }
    /// The captions of the words shown (see `talk_layout::captions_look`): their lines, two to a
    /// page, how many pages those are and the one shown. No lines where the talk has the panel.
    const std::vector<std::string>& caption_lines() const { return caption_lines_; }
    static constexpr int lines_of_a_caption = 2;
    int caption_pages() const {
        return (static_cast<int>(caption_lines_.size()) + lines_of_a_caption - 1) /
               lines_of_a_caption;
    }
    int caption_page() const { return caption_page_; }
    /// Whether the list of what was said is open over the talk.
    bool review_open() const { return review_; }
    /// The box the choice `k` of a talk with captions is clicked in, as last laid out.
    render::rect choice_box(int k) const;
    /// Shows the talk through `presenter` (a room's) instead of on a page of its own: the talk
    /// draws nothing, takes no key of its own, steps no scene and opens no save, and the presenter
    /// is told each node's words and offers and gives the one chosen.
    /// With `scene_runs` the scene and the speaker go on playing meanwhile (a call draws them).
    void set_presenter(std::shared_ptr<talk_presenter> presenter, bool scene_runs = false) {
        presenter_ = std::move(presenter);
        presented_ = -1;
        scene_runs_ = scene_runs;
        if (runner_.asks_answers()) // (what shows the answers says how many there may be)
            rebuild_menu();
    }
    bool presented() const { return presenter_ != nullptr; }
    /// Whether the state the talk is at has nothing to answer: it only goes on.
    bool only_goes_on() const {
        const auto* const state = runner_.current();
        return state && !state->continue_to.empty();
    }
    /// The words shown now are kept for the review, as words shown with captions are.
    void hear_words();
    /// Shows the page `page` of the captions (a call that goes to full screen opens at the page it
    /// was showing).
    void show_caption_page(const render::renderer& r, int page) {
        make_captions(r);
        caption_page_ = std::clamp(page, 0, std::max(0, caption_pages() - 1));
    }
    /// A call shows the page `page` of them on the view screen (the speaker says its words).
    void caption_heard(int page) { page_heard_ = page; }
    /// The captions' lines for what is said now, broken as the full screen breaks them.
    const std::vector<std::string>& captions_now(const render::renderer& r) {
        make_captions(r);
        return caption_lines_;
    }
    /// Draws the call on its way from the view screen (`grown` 0: in `window`, part of the
    /// cockpit's space `screen`) to the talk's own page of captions (`grown` 256: all of
    /// `screen`), in the cockpit's space. On the view screen a caption's lower line ends at
    /// `foot`.
    void draw_call_frame(render::renderer& r, const render::rect& window,
                         const render::rect& screen, int grown, int foot);
    /// Where the replies of the page of captions stand, and the colour of the page under them.
    render::rect replies_area() const;
    /// Where the plain page has the replies, drawn with `font` (the page has its metrics).
    ui::placed_answers placed_replies(const render::renderer& r, const content::font& font) const {
        return default_talk_page_for(*metrics_, r, font, answers_).replies;
    }
    content::rgb page_ground() const;
    /// Ends the talk's tune, or has it begin again at the next tick.
    void stop_tune(screen_context& ctx) const {
        if (tune_started_ && tune_after_ != 0)
            ctx.play_number(tune_after_);
    }
    void restart_tune() { tune_started_ = false; }
    /// The offers whose choice runs an action that starts with `prefix` are closed while `why`
    /// says a reason: they are drawn with it after their label (on a page of captions) and are not
    /// taken. A call closes the trade so in a fight.
    void close_offers(std::string prefix, std::function<std::string()> why) {
        closed_prefix_ = std::move(prefix);
        closed_why_ = std::move(why);
    }
    /// Why offer `k` (as shown) is closed now: empty where it is open.
    std::string offer_closed(std::size_t k) const;
    /// What is done round each choice taken, outside what `set_sync` gave.
    void around_choices(std::function<void()> before, std::function<void()> after) {
        sync_ = [sync = std::move(sync_), before = std::move(before),
                 after = std::move(after)](bool done) {
            if (!done)
                before();
            if (sync)
                sync(done);
            if (done)
                after();
        };
    }
    /// What is done round what `set_ended` gave, however the talk comes to its end. It is given
    /// after `set_ended`.
    void around_end(std::function<void()> before, std::function<void()> after) {
        ended_ = [ended = std::move(ended_), before = std::move(before), after = std::move(after)] {
            before();
            if (ended)
                ended();
            after();
        };
    }
    /// The talk is left before its end (the room it is shown in is left): what its end does is
    /// done now (`set_ended`), once; nothing where it has ended already.
    void leave_unfinished() { end_talk(); }

private:
    std::shared_ptr<talk_presenter> presenter_;
    std::string closed_prefix_;
    std::function<std::string()> closed_why_;
    bool scene_runs_ = false;
    bool in_person_ = false;
    std::function<std::unique_ptr<screen>()> leave_page_;
    int presented_ = -1;  ///< the `menu_serial_` the presenter was last told
    int menu_serial_ = 0; ///< counts the offers made afresh
    /// Tells the presenter of the node shown, where it has changed.
    void present();
    /// Whether the translator display is what the talk is shown in now.
    bool translated() const { return tr_ && scene_ && !presenter_; }
    void rebuild_menu();
    void draw_default(screen_context& ctx);
    /// How many pages the words said take on the plain page.
    int words_pages(const screen_context& ctx);
    /// The plain page's words turned by the player; true where the wheel or a click did it.
    bool turn_words(const screen_context& ctx);
    /// Lets the pointer choose among the plain page's lines: `chosen` is set to the line a click
    /// took. True when the pointer took the input this tick (a click, on a line or not).
    bool point_at_choice(const render::renderer& r, const content::font& font,
                         const input::input_state& in, int& chosen);
    std::string inserted(std::string text) const;
    /// An answer as the words file or a script has it (nothing set into it yet, and a words file's
    /// line breaks and spaces kept).
    struct answer_words {
        std::string text;
        int text_id = -1; ///< which text of the words file it is (-1: a script's)
    };
    /// The answers of a node: the left-hand list, then the buttons.
    struct node_answers {
        std::vector<answer_words> left, right;
        int left_count() const { return static_cast<int>(left.size()); }
        int right_count() const { return static_cast<int>(right.size()); }
    };
    /// The answers of node `n` as the talk shows them: the dialogue file's, with the state's own
    /// list in place of its left one.
    node_answers shown_node(std::size_t n) const;
    /// Those, with every button shown.
    node_answers listed_node(std::size_t n) const;
    /// The most lines of a state's list shown where the talk is shown now.
    std::size_t most_lines() const;
    /// What a shown answer says, with the words set into it, as one line.
    std::string label_of(const answer_words& answer) const;
    /// The same as the translator's panel has it: the spaces and line breaks of the words file stay
    /// (a few of the originals' labels end in a space, and are compared and drawn with it).
    std::string panel_label(const answer_words& answer) const;
    /// What node `n` says on the translator's panel: `said`, under the name of a speaker who is not
    /// the one talked to.
    std::string panel_words(std::size_t n) const;
    /// `text` with each "{name}" in it filled, the pilot's among them.
    std::string with_names(const std::string& text) const;
    /// The name of the one talked to, as it is now.
    std::string talker() const;
    /// The state's own speaker, by name: empty where the one talked to speaks.
    std::string other_speaker() const;
    /// The words an insert stands for, had anew.
    void take_names();
    /// The words set into the talk may have changed while a page was over it: the answers, and
    /// those a script gives, are made afresh where they have.
    void refresh_answers();
    std::map<std::string, std::string> names_;
    bool told_of_more_ = false; ///< that a script gave more answers than can be shown
    /// A node that goes on by itself: a tick of its time passes, its pages are turned evenly over
    /// it, and `chosen` is set to its one answer as it ends.
    void step_going_on(screen_context& ctx, int& chosen);
    int going_ticks_ = 0, going_of_ = -1;
    bool held_still_ = false;
    /// The right-hand buttons of the node shown that the talk leaves out (a call between ships
    /// offers no trade).
    std::vector<std::size_t> hidden_buttons() const;
    /// The runner's option for the one numbered `k` among those shown.
    std::size_t option_of(std::size_t k) const;
    /// What node `n` says, with the words and figures set into it.
    std::string said(std::size_t n) const;
    void tell_words() const;
    void tell_choice(int option) const;
    void tell_state() const;
    observer observer_;
    file_keys file_keys_;
    // The talk with captions (translator_captions.cpp).
    /// The layout's captions, where the talk is shown with them now.
    const talk_layout::captions_look* captions() const {
        return translated() && tr_->layout.captions ? &*tr_->layout.captions : nullptr;
    }
    /// Makes the captions of the words shown, and notes them for the review, where they are new.
    void make_captions(const render::renderer& r);
    /// Words the captions already made, their choices and their line of the review afresh, where
    /// the word set in them may have changed; the page and the choice stay.
    void refresh_captions(const render::renderer& r);
    /// The box of the choices, as wide as the widest of them.
    void place_choices(const render::renderer& r);
    /// Takes a tick's keys and pointer: `chosen` is set to the choice taken.
    void captions_input(screen_context& ctx, int& chosen);
    void draw_captions(screen_context& ctx);
    void draw_review(screen_context& ctx);
    void open_review(const render::renderer& r);
    void scroll_review(int by);
    /// A line of the list as it is drawn.
    struct review_line {
        std::string text;
        bool name = false;                  ///< who speaks
        bool reply = false, marked = false; ///< a choice of the player's; its first line
    };
    std::vector<heard> transcript_;
    std::vector<std::string> caption_lines_;
    std::vector<review_line> review_lines_;
    content::image shade_;   ///< the soft shade behind the captions
    render::rect choices_{}; ///< the choices' boxes: the first one, a step of `h` apart
    int choice_rows_ = 1;    ///< the choices under each other, as last laid out
    int caption_page_ = 0, captions_of_ = -1, review_first_ = 0, review_rows_ = 1;
    bool review_ = false;
    bool untold_ = true; ///< the words shown have not been told yet
    std::function<std::string(int node)> insert_;
    std::function<std::string()> pilot_name_;
    /// The word for the node shown, asked once as the node comes up (a mod may be what answers, and
    /// is not to be asked as the screen draws).
    mutable std::optional<std::pair<int, std::string>> word_;
    bool word_stale_ =
        false; ///< a page was put over the talk: what the word names may have changed
    const std::string& word_for(int node) const;
    std::function<void(bool after)> sync_;
    std::function<void()> ended_;
    std::function<std::unique_ptr<screen>()> after_;
    std::function<std::unique_ptr<screen>()> pages_over_;
    std::function<std::unique_ptr<screen>(std::unique_ptr<screen>)> ends_in_page_;
    /// The talk ended with a page over it, and ends in a page of its own once that has gone.
    bool ends_after_page_over_ = false;
    /// Leaves the talk for the page an action handed on.
    screen_action end_in_page(screen_context& ctx);
    void end_talk() {
        if (auto ended = std::exchange(ended_, {}))
            ended();
    }
    int tune_ = 0, tune_after_ = 0;
    bool tune_started_ = false;
    std::shared_ptr<const dialog::conversation> conversation_;
    std::shared_ptr<const formats::dialog_bin> bin_;
    std::string speaker_;
    action_handler handler_;
    std::unique_ptr<screen> pending_;
    dialog::conversation_runner runner_;
    ui::scheme_finder scheme_;
    ui::answer_list answers_; ///< the replies (the plain page's buttons, or the plain list)
    std::size_t option_count_ = 0;

    // The translator display.
    void draw_translator(screen_context& ctx);
    // The translator's pointer: the place it is on (1..10, 99 for none) and what to do on a key or
    // click.
    int place_at(int x, int y) const;
    bool place_usable(int place) const;
    int first_place() const;
    int start_place() const;
    void move_place(int direction);
    /// The choice a place stands for, -1 for none.
    int choice_of(int place) const;
    int lines_of_text() const;
    /// The right-hand buttons a node shows (FIGHT goes when the species' flag is set).
    int right_count_of(const node_answers& n) const;
    /// Whether node `node`'s words run on below the window, shown from line `first_line` at `y`
    /// down it.
    bool words_below(std::size_t node, int first_line, int y) const;
    /// Whether the words can be moved by the scroll button `button` (1 up, 2 down) now.
    bool can_scroll(int button) const;
    void begin_scroll(int button);
    void restart_flash(int first);
    std::array<content::rgb, 256> cycled_colours(const std::array<content::rgb, 256>& base) const;
    /// The colours of the scene's terrain that turn, if any do.
    const talk_layout::terrain_colours* terrain_colours() const;
    /// Whether the scene's terrain flickers at random.
    bool flickers() const;
    /// The place numbered `id` (1 to 10).
    const talk_layout::place& place_numbered(int id) const;
    std::optional<translator> tr_; ///< (its layout's colours: the entries they were last drawn in)
    ui::given_colours given_;      ///< those colours as the layout gives them
    std::bitset<256> scene_entries_,
        turning_entries_; ///< what its pictures are drawn in; what turns
    ui::kept_places places_;
    /// Puts the layout's colours in entries that the talk's pictures leave free, of the palette as
    /// it stands; `over` what is drawn already.
    void place_colours(render::renderer& r, bool over);
    std::optional<default_metrics> metrics_;
    std::shared_ptr<const content::image> scene_picture_;
    kept_pictures scene_kept_; ///< that picture, where it is in full colour, as drawn
    ui::words_box words_; ///< the plain page's words
    int paged_node_ = -2; ///< the node whose words are shown (a new one starts at their first page)
    std::unique_ptr<animated_scene> scene_;
    /// Whether `scene_` holds the actors alone, on a clear picture, and the terrain is drawn by
    /// itself under them (one in full colour, or with sprites between the two).
    bool terrain_apart_ = false;
    std::vector<sprite_figure> terrain_figures_; ///< the translator's `terrain_sprites`, playing
    sprite_pictures drawn_{16}; ///< the talk's pictures in full colour, in 256 colours
    /// The speaker that is a sprite, and whether the words shown are still to be said by it.
    std::unique_ptr<sprite_speaker_view> speaker_view_;
    bool speak_due_ = true;
    void step_speaker(const screen_context& ctx);
    /// A speaker that is a 3D model says the words of a page as the page comes up: the last page it
    /// has said, and the words of page `page` of node `node` (from 0) as they are shown now.
    int spoken_page_ = 0;
    int page_heard_ = 0; ///< of the captions, the last a call has shown
    std::string page_words(const screen_context& ctx, std::size_t node, int page);
    /// The page of the words that is shown now.
    int shown_page() const;
    /// The face the state's `expression` names, or the speaker's own.
    void express_state();
    std::set<std::string> untold_looks_; ///< expressions the speaker has not, each told of once
    /// Where the speaker is drawn, on the translator's scene shown in `area` of the view.
    speaker_stage scene_stage(const render::rect& area) const;
    /// Whether the terrain is in full colour.
    bool full_colour_terrain() const {
        return tr_ && tr_->backdrop->format == content::pixel_format::rgba8;
    }
    /// The picture `p` of the talk as `r` draws it: a renderer of 256 colours is given one in full
    /// colour in the nearest of them. (`p` is one the talk keeps.)
    const content::image& as_drawn(const render::renderer& r, const content::image& p);
    /// Draws the terrain with its sprites and the scene's actors over it, its corner at (`x`, `y`)
    /// of `v`, stretched to `w` by `h` where `stretched`. (The speaker that is a sprite is drawn
    /// after it.)
    void draw_scene(render::renderer& r, const render::view& v, int x, int y, int w, int h,
                    bool stretched);
    /// Draws the sprite speaker fitted to the plain page's scene frame `area`.
    void draw_scene_sprite(render::renderer& r, const ui::theme& colours, const render::rect& area);
    /// The sprites cut from the buttons' picture: scroll up and down, a choice's button, and each
    /// lit.
    struct cut_sprites {
        content::image scroll_up, scroll_down, button, scroll_up_lit, scroll_down_lit, button_lit,
            right_button, right_button_lit;
    } sprites_;
    int updates_ = 0, scene_steps_ = 0, terrain_ = 0, turned_ = 0, place_ = 99, scrolled_ = 0;
    bool placed_ = false, keyed_ = true;
    // The flashing of the lit button: when the node began (in ticks of the 18.2 Hz clock), how many
    // of the toggles it makes have been seen, which way the next one goes, and when the last red
    // one began.
    /// The tick of the original's clock at which the pointer's place goes dark after a choice.
    int dark_from() const { return (taken_at_ + 2) & ~1; }
    int node_tick_ = 0, toggles_seen_ = 0, flash_phase_ = 0, red_since_ = -100, first_toggle_ = 2;
    // A choice takes effect two ticks after it is made (the old words stay, without the lit
    // button).
    const std::map<std::string, std::int64_t>* vars_ = nullptr;
    int taken_ = -1, taken_at_ = 0, picked_ = -1;
    // The words' scrolling: which way one is under way (1 down the text's start, 2 towards its
    // end), and when it began.
    int scroll_dir_ = 0, scroll_from_ = 0;
    bool click_ = false, lit_ = false;
    // A home world's terrain flickers at random: its colours turn a step a tick for sixteen ticks,
    // then are set back, once in a while (one tick in twenty starts it).
    int flicker_seen_ = 0, flicker_left_ = 0, flicker_turns_ = 0;
    core::shared_rng chance_; ///< the game's random numbers (see `draw_from`)
};

/// The palette a 3D screen runs on. The ship palette owns all 256 colours, so the screen's text
/// pens are the nearest colours in it to the toolkit's, and the toolkit's palette comes back on
/// exit.
struct ship_palette {
    std::vector<content::rgb> saved;
    render::ink text = 0, dim = 0, highlight = 0, frame = 0;
    bool active = false;

    static int nearest(const content::palette& p, const content::rgb& want);
    void apply(render::renderer& r, const content::palette& ship, const ui::theme& t);
    void restore(render::renderer& r);
};

/// The ships on show: the title menu's viewer. Species after species (the player's people first),
/// each ship of a species in turn comes closer out of the distance, turning, with the stars
/// streaming past; a key or a button brings the next, Escape leaves, and after the last it ends by
/// itself (or, with `loop`, goes back to the first). With the second fire button of a stick held as
/// it opens, every species the table has is shown and not only the first seven.
class ship_view_screen final : public screen {
public:
    std::string_view name() const override { return "ship_view"; }
    core::layout_space layout() const override { return parade_.space; }
    /// The player's ships and what any 3D view of ships needs.
    struct assets {
        std::shared_ptr<const formats::model_catalog> models;
        std::shared_ptr<const space3d::trig> trig;
        content::palette palette; ///< the whole 256-colour palette the ships are drawn with
        std::array<std::uint8_t, 256> colours{}; ///< a model's colour number -> palette index
        std::string title;
        present::presentation* presentation =
            nullptr; ///< what draws the ships (not owned; null: draws no models)
    };
    struct shot {
        int model = 0, distance = 0;
        std::string name;  ///< what the ship is called, shown under it (empty: no words are shown)
        std::string about; ///< a line about it, shown under its name
    };
    /// One species' ships and colours.
    struct fleet {
        std::shared_ptr<const formats::model_catalog> models;
        content::palette palette;
        std::optional<flight::palette_blink>
            blink{}; ///< the cockpit's changing colours, for ships drawn in them
    };
    /// How one species' ships are shown.
    struct ship_look {
        int pitch = 0;                   ///< how far its ships are tipped
        int lights = 0xFF;               ///< which of a ship's lit parts show, a bit each
        std::map<int, int> model_lights; ///< ... for these models
    };
    struct parade {
        present::presentation* presentation =
            nullptr; ///< what draws the ships (not owned; null: draws no models)
        std::shared_ptr<const space3d::trig> trig;
        std::shared_ptr<const flight::flight_math> math;
        flight::starfield::tables star_tables;
        std::vector<std::vector<shot>> species_list; ///< by species, the player's people first
        std::vector<ship_look> looks; ///< by the same places (none: every part lit, level)
        std::vector<std::size_t>
            only; ///< the places of `species` to show (empty: as the original chooses)
        std::uint16_t pitch = 0; ///< how far the eye looks down on them
        /// The space the page is laid out in. The original's (320 by 200) has the picture alone;
        /// another has the picture above the ship's name and line, in that space.
        core::layout_space space{};
        bool closing_sound = true; ///< whether a sound ends it
        /// Whether the first ship comes again after the last, so that only Escape leaves (a pack's
        /// viewer asks for it with `loop`); the original's ends by itself.
        bool loop = false;
        /// Whether the left mouse button turns the ship by hand and the wheel zooms it (a pack's
        /// viewer asks for it with `hand`); the original's has neither.
        bool hand = false;
        /// The ships of the species at this place of `species`; nothing if its files are not there.
        std::function<std::optional<fleet>(std::size_t species)> load;
    };
    ship_view_screen(parade p, core::shared_rng chance);

    screen_action update(screen_context& ctx) override;
    void draw(screen_context& ctx) override;

    /// The ship on show as it is to be drawn.
    struct pose {
        int model = 0;
        std::uint16_t heading = 0, pitch = 0;
        std::uint16_t screen_pitch = 0; ///< the hand's tip about the screen's horizontal axis
        /// What the renderer takes: the turn and the tip, then the hand's tip (see `oriented`).
        space3d::mat3 orientation{};
        std::int32_t y = 0, z = 0; ///< down and away from the eye
        int zoom = 16;             ///< in sixteenths: 16 is the usual framing
        std::array<std::int16_t, 32> animation{};
    };
    pose posed() const;
    /// The orientation of a ship turned by `heading` about its own vertical axis and tipped by
    /// `pitch` (as its species is), and then tipped by `screen_pitch` about the screen's horizontal
    /// axis, whatever way the ship faces: dragging up (a screen pitch the less) lifts the end of
    /// the ship that is nearest the viewer.
    static space3d::mat3 oriented(const space3d::trig& trig, std::uint16_t heading,
                                  std::uint16_t pitch, std::uint16_t screen_pitch);
    std::size_t species() const { return species_; }
    const shot& showing() const { return parade_.species_list[species_][shot_]; }
    int distance() const { return shown_distance_; }
    std::uint16_t spin() const { return shown_spin_; }
    /// How far the hand has turned the ship (the left mouse button held and dragged: across the
    /// page's width is half a turn) from where it turns by itself: about the ship's own vertical
    /// axis, as its own turn is. Up and down is a tip about the screen's horizontal axis, as seen
    /// after the turn, so it lifts the near end of the ship from any heading. The ship's own turn
    /// waits while the button is held and goes on, from the angle it was left at, when it is let
    /// go; the next ship starts square.
    std::uint16_t hand_yaw() const { return hand_yaw_; }
    std::uint16_t hand_pitch() const { return hand_pitch_; }
    /// How large the ship is shown, in sixteenths of its usual size (the mouse's wheel: a notch is
    /// two sixteenths, from 8 to 48; the next ship starts at 16).
    int zoom() const { return zoom_; }
    static constexpr int zoom_usual = 16, zoom_least = 8, zoom_most = 48, zoom_notch = 2;

private:
    static constexpr int usual_places = 7, first_distance = 2000, speed = 100, ticks_per_frame = 4,
                         frame_rate = 15;
    /// Takes up the first species from `species_` on that has ships to show.
    bool muster();
    void frame();

    parade parade_;
    core::shared_rng rng_;
    fleet fleet_;
    std::size_t species_ = 0, shot_ = 0, count_ = 0;
    int distance_ = first_distance, shown_distance_ = first_distance;
    std::uint16_t spin_ = 0x8000, shown_spin_ = 0x8000; // (the turn starts half way round)
    int clock_ = 0, clock_skip_ = 0;
    std::uint16_t hand_yaw_ = 0, hand_pitch_ = 0;
    int zoom_ = zoom_usual;
    bool hand_held_ = false; ///< the left mouse button is down: the ship's own turn waits
    bool begun_ = false, new_colours_ = false, first_of_species_ = true;
    flight::starfield stars_;
    ship_palette palette_;
    present::view3d view3d_;
    std::unique_ptr<present::model_painter> painter_;
    std::vector<std::uint8_t> picture_;
    /// The meshes of a presentation that draws them, over the picture.
    render::mesh_layer mesh_layer_;
};

/// Flying a ship through space: the pilot turns with the arrow keys (Shift rolls), `F` sets full
/// throttle, `=` and `-` change it by ten, and a few objects drift in the dark to fly past. Turning
/// and movement are the original's (see games/common/flight); the ship's top speed, the frame rate
/// and the scene are stand-ins until those parts of the original are decoded.
class flight_screen final : public screen {
public:
    std::string_view name() const override { return "flat_flight"; }
    struct assets {
        ship_view_screen::assets view;
        std::shared_ptr<const flight::flight_math> math;
        /// The catalog entries to scatter around the ship (whole ships, not wreckage).
        std::vector<std::size_t> scene_models;
    };
    explicit flight_screen(assets a);

    screen_action update(screen_context& ctx) override;
    void draw(screen_context& ctx) override;

    const flight::space_object& ship() const { return ship_; }
    const flight::attitude& attitude() const { return attitude_; }
    std::int16_t throttle() const { return throttle_.target; }

private:
    struct body {
        std::size_t model;
        std::int16_t x, y, z;
    };
    assets assets_;
    flight::space_object ship_;
    flight::attitude attitude_;
    flight::throttle throttle_;
    std::vector<body> bodies_;
    int frame_clock_ = 0;
    ship_palette palette_;
    present::view3d view3d_;
    std::unique_ptr<present::model_painter> painter_;
    std::vector<std::uint8_t> picture_;
    render::mesh_layer mesh_layer_; ///< where the presentation draws meshes
};

/// A practice fight against an enemy species: fly the player's ship, shoot with Space, and the
/// enemy ships hunt you by the original's rules (see games/common/combat). Ship colours come from
/// each side's palette: the player's, with the enemy species' own colours over its top 64 entries.
/// What the graphics detail (3, the most, down to 1) is called.
inline std::string detail_name(int detail) {
    return detail >= 3   ? std::string("Full")
           : detail == 2 ? core::tr("screens.still_target")
                         : core::tr("screens.simple_ships");
}

/// How many ticks of the game's clock a frame of a fight takes (never fewer than 4, as the
/// original's never is).
inline constexpr int combat_ticks_per_frame = 4;

/// The rows of a craft panel's charge piece for a blaster `charge` (0 to 0x800, below 0 in the
/// original games after a volley) and a full reading of `rise` rows: the shift rounds down, as the
/// original's does.
inline constexpr int charge_rows(int charge, int rise) {
    return (charge * rise) >> 11;
}

/// The cockpit and its fight. What both worlds of fights share is here: the frame loop, the
/// player's orders, the ship, the console's lines and the cockpit's picture. What a world of its
/// own does is in the screen of that world, which derives from this one and answers the world's
/// hooks below (`dos_combat_screen` for the original games' world, in dos_combat_screen.h, and
/// `wide_combat_screen` for the wide one, in wide_combat_screen.h); a game's rules make them
/// (`cockpit_maker`).
class combat_screen : public screen {
public:
    /// A blow on the player's ship as the fight's step has dealt it, for `assets::on_ship_hit`.
    struct ship_blow {
        combat::event::blow how = combat::event::blow::bolt; ///< what struck
        /// Its damage in the fight's points; for a beam that drains the ship's systems with no
        /// blow on its hull, the points of the systems it cost.
        int amount = 0;
        /// The shields took it (nothing of the ship was touched), the ship took it, or it got
        /// past the shields to systems that had nothing left to break (and wore no hull).
        enum class result { hull, shield, turned } what = result::hull;
        /// The ship's systems (its bays, by their names) with a part that worked before the blow
        /// and does not after it (a ram's broken panel too), in the order of the bays.
        std::vector<std::string> broken;
    };
    std::string_view name() const override { return practice_ ? "practice_fight" : "cockpit"; }
    /// Makes this a practice fight (from the menu): Escape leaves it, and the cockpit's chart,
    /// status page and probe are not there.
    void set_practice(bool practice) { practice_ = practice; }
    /// A fight of a journey does not end the cockpit: when it is won the ship flies on in it, with
    /// nothing hostile left (the original's only returns to the quiet cockpit). Otherwise the
    /// screen leaves.
    void set_stays_after_win(bool stays) { stays_after_win_ = stays; }
    /// One hit of the emergency spindrive, as it is shown: the line, whether something broke, and
    /// the ship after it.
    struct drive_hit {
        std::string line;
        bool broke = false;
        combat::ship_holder ship;
    };
    /// Shows `hits` one after another over this cockpit, the world standing still, then goes on to
    /// the screen `after` makes.
    void show_drive_hits(std::vector<drive_hit> hits,
                         std::function<std::unique_ptr<screen>()> after);

    struct assets {
        /// The stars on the screen before, which the cockpit goes on with as they are when it is
        /// first shown (none: it scatters its own).
        std::shared_ptr<const flight::starfield> stars;
        ship_view_screen::assets player; ///< the player's models, palette and the 3D maths
        std::shared_ptr<const formats::model_catalog> enemy; ///< the enemy species' models
        content::palette enemy_palette;                      ///< only entries 192..255 are used
        /// The colours a fleet that fades from sight in one piece wears instead (Hyperspeed's
        /// species 29).
        std::optional<content::palette> cloak_palette;
        std::shared_ptr<const flight::flight_math> math;
        std::shared_ptr<const combat::hit_boxes> boxes;
        /// The solid box a struck shield shows in place of a ship, as many as its shape has.
        std::shared_ptr<const formats::model_catalog> shield_box;
        std::shared_ptr<const combat::enemy_species> species; ///< its rules and set-ups
        std::shared_ptr<const combat::weapon_stats> weapons;
        combat::fight_options options; ///< the rules turned on or off
        combat::fight_numbers numbers; ///< the numbers the fight is made of
        combat::fight_shape shape;     ///< the size of the table of objects
        /// Which world the fight is flown in (the original games' unless the game says wide) and
        /// the wide world's numbers.
        combat::fight_world world_numbers;
        std::string enemy_name;
        /// Another species fighting beside `species`, where an encounter places the ships of
        /// several: its models are the file 2 and up, in the order of this list.
        struct ally {
            int species = 0;
            std::shared_ptr<const formats::model_catalog> models;
            combat::fight_traits traits;
            std::array<std::uint8_t, 8> salvage{0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
        };
        std::vector<ally> allies;
        /// The ally that is the species of this number, or null.
        const ally* ally_of(int number) const {
            for (const auto& one : allies)
                if (one.species == number)
                    return &one;
            return nullptr;
        }
        /// Where the ship is as the cockpit opens, where not where every ship begins (the wide
        /// world only): whole units from the middle of the space.
        struct start_place {
            std::array<int, 3> at{};
            std::uint16_t heading = 0, pitch = 0;
        };
        std::optional<start_place> player_start;
        int level = 2; ///< which set-up of the enemy fleet
        /// How fast the ship turns, in percent of what its parts give (an encounter may change it).
        int turning_percent = 100;
        /// The number of the fight's system among its cluster's.
        int system_number = 0;
        /// Start in the approach (nobody has fired yet) instead of in the fight itself.
        bool approach = false;
        /// The species has a treaty with the player (the approach does not warn the ship off).
        bool treaty = false;
        /// The lines: one for each `combat::fight_message`, in that order, then what comes
        /// before and after the number in a demand and after it when it is met (empty: none shown).
        std::array<std::string, 12> messages;
        /// The small font the lines in the bar under the view are set in (empty: the body font).
        content::font message_font;
        /// What the enemy species' wreckage can give (an item of the ship's spares each, 0xFF:
        /// none).
        std::array<std::uint8_t, 8> salvage{0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
        /// The player's ship as it goes into the fight.
        combat::ship_holder ship;
        /// The cockpit's picture (the whole 320 x 200 screen with its own palette). Without it the
        /// fight is drawn on a plain field with text under it.
        std::shared_ptr<const content::image> cockpit;
        /// The same in full colour, seen where nothing live is drawn (null: none).
        std::shared_ptr<cockpit_picture> cockpit_view;
        /// How much fuel the ship has now, for the gauge on the right panel (none: a full tank).
        std::function<int()> fuel;
        int missiles = 10; ///< in the ship's store (one for every kind)
        /// For each kind of craft the player launches, the number of the item of the ship's spares
        /// it is (-1: none, the store above serves it): a launch spends one and needs one.
        std::array<int, combat::weapon_stats::types> launch_items{-1, -1, -1};
        /// The number of the item of the ship's spares a probe is (-1: none): a launch spends one.
        int probe_item = -1;
        int damage_unit = 0xC0; ///< damage to a point of the ship (the game's combat rules)
        /// How the species answers being approached (none: the original's answer).
        combat::fight_traits traits; ///< what the fight asks about the species met
        std::optional<combat::approach_rules> approach_rules_given;
        /// How much of a species' hit reaches the ship (empty: all of it).
        std::function<int(int species, int amount)> hit_amount;
        /// Applies that to the ship's systems and returns what found nothing to break (empty:
        /// `ship_systems::hit`).
        std::function<int(combat::ship_model&, int species, combat::hit_effect effect, int amount,
                          core::rng&)>
            systems_hit;
        /// The picture a missile is flown from: the same size as the cockpit's, with a wide view
        /// across the top and the missile's own instruments below.
        std::shared_ptr<const content::image> missile_panel;
        /// The same in full colour (null: none).
        std::shared_ptr<cockpit_picture> missile_view;
        /// The pictures of the kinds of craft the layout gives a place of their own
        /// (`cockpit_layout::crafts`, one entry for each, in order): the panel the craft is flown
        /// from and the frame laid over its view. An empty one is the missile's panel, or none.
        struct craft_pictures {
            std::shared_ptr<const content::image> panel, frame;
            std::shared_ptr<cockpit_picture> view{}; ///< the panel in full colour (null: none)
        };
        std::vector<craft_pictures> craft_art;
        /// The bars on the missile panel that show how the ship's systems are doing: the position
        /// and size of each, and what it counts up to (the original's tables).
        std::array<std::uint8_t, 29> gauge_bars{};
        /// The names of the ship's five groups of systems and of its hold, for the missile panel.
        std::array<std::string, 6> system_names;
        /// The bracket put round the chosen target (17 x 11, colour 0 clear).
        std::shared_ptr<const content::image> bracket;
        /// What colours the stars are and how speed pushes them (from the game's data).
        flight::starfield::tables star_tables;
        /// How far the radar sees and the box round its chosen mark.
        flight::radar::tables radar_tables;
        /// The 55 lights on the cockpit's panels that show how each fitted item is doing: where
        /// each is (x, y, width, height), in the original's order (the groups of 13, 13, 10, 7 and
        /// 12).
        using light_rect = ::starspeed::games::screens::light_rect;
        std::vector<light_rect> lights;
        /// The palette entries the red glow on the cockpit takes its shades from (entries 26..30
        /// are the glow).
        /// What the blinking colours step through (from the game's data).
        flight::palette_blink::tables blink_tables;
        std::array<int, 6> glow_shades{163, 163, 164, 165, 165, 164};
        /// The colours of a light: not fitted, fitted but not working, working, and hit.
        std::array<std::uint8_t, 4> light_colours{73, 168, 174, 13};
        /// Called when the player leaves the fight, with the ship as the fight left it, the
        /// missiles in the store, and whether the fight was won (the enemy gone, not fled from).
        std::function<void(const combat::ship_model&, int missiles, bool won)> on_end;
        /// Called as the fight ends (just before `on_end`) with how it ended: won, paid off (a
        /// demand met), or lost (left, fled from, or given up).
        std::function<void(combat::fight_end)> on_outcome;
        /// Called once, when there is shooting: as the enemy opens fire or the player does, or as
        /// the cockpit first moves if they already have.
        std::function<void()> on_hostilities;
        /// The console's lines of a ship with a hull (`fight_words`; each empty: nothing is
        /// said): the first time in a fight that a hit wears it, when it first falls low ("%d"
        /// for the percent left), and as the ship breaks up.
        std::string hull_hit, hull_low, hull_breached;
        /// What follows a ship destroyed (a hull worn to nothing), in place of every screen; null,
        /// or none made, goes back where the fight began, as a practice fight always does.
        std::function<std::unique_ptr<screen>()> on_destroyed;
        /// Called instead when the player abandons the ship in the escape pod.
        std::function<void()> on_pod;
        /// What follows the pod's end instead of going back where the fight began (the ship's
        /// arrival at the home base); null for nothing.
        std::function<std::unique_ptr<screen>()> after_pod;
        /// What follows a fight that is left by going back where it began (not a practice fight,
        /// and not one the ship stays in): the screen to put in its place, or null to go back as
        /// usual. Called after `on_end`.
        std::function<std::unique_ptr<screen>()> after_end;
        /// The save and load dialogs (Alt with G or L): the dialog to go over the cockpit, given
        /// where a loaded game's screen is to be put; and what is said when there is a battle on.
        /// `self` is the cockpit that asks (what it is in the middle of, a meeting, goes in a
        /// save).
        std::function<std::unique_ptr<screen>(
            bool saving, std::shared_ptr<std::unique_ptr<screen>> sink, const combat_screen& self)>
            on_file_dialog;
        std::string no_save_in_battle;
        /// What the save key says where the game declares that the cockpit may not be saved at.
        std::string not_saved_here;
        /// A game that says where it may be saved is saved from a cockpit at rest only: the save
        /// key says `not_saved_here` while the ship is in the drive or coming out of it, or while a
        /// craft or probe is out.
        bool save_at_rest_only = false;
        /// The status page (the C key): the screen to go over the cockpit.
        std::function<std::unique_ptr<screen>()> on_status;
        /// The probe key: what is said when it is launched, and what it finds when it has flown its
        /// time (the line to say).
        std::string probe_launched;
        std::function<std::string()> probe_reply;
        /// What the probe opens when it has a system to read (the system's page); null for none.
        std::function<std::unique_ptr<screen>()> probe_system;
        /// Where talks are held over the live cockpit (the talk layout's `live_call`): the call
        /// the hail key places, to the system the ship is at (null: none can be placed, and the
        /// talk is had as `probe_system` has it). `cockpit` is the one the call is held in.
        std::function<std::unique_ptr<live_call>(combat_screen& cockpit)> make_call;
        /// A call a script offers, which rings in the cockpit until it is answered (by the hail
        /// key, from any view) or rings out.
        struct ringing {
            std::string speaker;
            std::string words; ///< the console's line
            std::string light; ///< the words of the light over the window
            int ring_every = 210;
        };
        /// Asked at each step of a cockpit that could be rung: a tick of the offer goes by, and
        /// the answer says what rings (`fight`: a fight is on, so that only a story call does).
        std::function<std::optional<ringing>(bool fight)> ring;
        /// The call offered, answered now: null if it cannot be held.
        std::function<std::unique_ptr<live_call>(combat_screen& cockpit)> answer_offer;
        /// A line the scripts have left for the console (`starspeed.notice`), taken as it is
        /// given: empty for none.
        std::function<std::string()> script_notice;
        /// The hail key (`flight.hail`) works in the cockpit too (a game with `journey_meetings`):
        /// by radio, free, it opens the talk with the system the ship is at (the same as the
        /// probe's `probe_system`, with no probe sent), where nothing is hostile; with no one to
        /// answer, `hail_reply` is said (`probe_reply` if there is none).
        bool hail_by_radio = false;
        std::function<std::string()> hail_reply;
        /// Tried first: a screen to go over the cockpit (the chart's information), or null.
        std::function<std::unique_ptr<screen>()> probe_chart;
        /// Tried before that, while nothing is hostile: the page the game's flow gives the system
        /// the probe reached (a screen to take the cockpit's place), or null.
        std::function<std::unique_ptr<screen>()> probe_page;
        /// The sheet of each of the layout's dials (see `cockpit_dial`), in their order.
        std::vector<std::shared_ptr<const content::image>> dial_sheets;
        /// The picture of each of the layout's glows (see `cockpit_glow`), in their order.
        std::vector<std::shared_ptr<const content::image>> glow_pictures;
        /// The place the compass points at: asked every frame, null or empty when none is chosen.
        /// Its direction is in the world's axes (x across, y ahead, z up; only the direction
        /// counts) and is the one the system's world lies in; its name goes on the compass's
        /// plate.
        struct destination_place {
            std::array<int, 3> direction{0, 1, 0};
            std::string name;
        };
        std::function<std::optional<destination_place>()> destination;
        /// What a dial of the source `ebb_days` reads (the game's clock): asked every frame. Null:
        /// the day 0 and no warning.
        std::function<clock_reading()> clock;
        /// What a bar or dial of the source `variable` reads: asked every frame.
        variable_reading variable;
        /// The bodies of a system as bodies of the fight's space (see `wide_scenery_bodies`). The
        /// fight must allow them (`scenery_bodies`) or they are not placed.
        using scenery_bodies_look = wide_scenery_bodies;
        scenery_bodies_look scenery_bodies;
        /// The world and the sun of the system at their true size and distance, as bodies of the
        /// fight's sky (see `wide_sky_bodies`; `sky_bodies` of the fight's numbers must allow
        /// them).
        using scenery_sky_look = wide_sky_bodies;
        scenery_sky_look scenery_sky;
        /// Whether a probe launched now costs no item: the system's probe is out already (the
        /// game's say). Without it a launch spends one of the probe item, if the game counts them.
        std::function<bool()> probe_free;
        /// Told the ship as a probe arrives, before the screen that answers it is made, so that the
        /// hold counts what the launch spent when that screen reads it (a game whose every probe
        /// spends an item).
        std::function<void(const combat::ship_model&)> before_probe_answer;
        /// What is said when the probe key finds none to spend (empty: nothing is said).
        std::string probe_none;
        /// Why the pod cannot be launched (empty if it can).
        std::function<std::string()> pod_refusal;
        /// The emergency spindrive: why the ship cannot use it (empty if it can), and what it does
        /// (damages the ship, which it is given to change) and the screen it leads to.
        std::function<std::string(const combat::ship_model&)> emergency_refusal;
        std::function<std::unique_ptr<screen>(bool in_battle, combat::ship_model&, int missiles,
                                              core::rng&, combat_screen&)>
            on_emergency; ///< returns the next screen, or null having asked this cockpit to show
                          ///< the hits
        /// Held (true) as the cockpit ends a fight to escape it by the emergency spindrive, and let
        /// go (false) once `on_emergency` has drawn the escape's damage: the end of the fight is
        /// told then, so that the damage is the fight's whatever the end's handlers draw.
        std::function<void(bool hold)> hold_end_told;
        /// The plain spindrive out of a fight (no damage): the ship it leaves with and the missiles
        /// in the store; and what it says when the enemy is still fighting.
        std::function<std::unique_ptr<screen>(const combat::ship_model&, int missiles)>
            on_spindrive;
        std::string spindrive_in_fight;
        /// Asked before the drive goes: a tampered one harms the ship and says so instead (empty:
        /// it goes).
        std::function<std::string(combat::ship_model&)> on_drive_trap;
        /// The engine room over the ship as it is in this cockpit (null: none).
        std::function<std::unique_ptr<screen>(combat::ship_model&)> on_engine_room;
        /// Whether a practice fight opens it too (default not, as the original games' practice).
        bool room_in_practice = false;
        /// Whether up and down steer the other way round; shared by the fights of a game (null:
        /// this one's own).
        std::shared_ptr<bool> airplane_control;
        /// The control layer of the cockpit (empty: the original's).
        controls::flight_controls_factory make_controls;
        /// The graphics detail the player has chosen with Alt-D (3, the most, down to 1), kept
        /// between cockpits; and what is said of it, before its name.
        std::shared_ptr<int> detail;
        /// The field of view the player has chosen, in degrees across the window (0 or null: the
        /// layout's own); read only where the layout lets it be chosen.
        std::shared_ptr<int> field_of_view;
        /// What a blow shows where it strikes and on the window (null or not given: nothing),
        /// and whether the player has it switched on (null: on). A fight of the wide world needs
        /// the numbers' `hit_effects` for any of it.
        std::shared_ptr<const combat::fight_effects> effects;
        std::shared_ptr<bool> hit_effects_on;
        /// The lighting the game asks for (null: none), which the wide world's views are drawn by,
        /// the player's choice of it (null: none was made), and the names of the models of a set in
        /// their order, by which it speaks of them.
        std::shared_ptr<const supply::pack_lighting> lighting;
        std::shared_ptr<const settings::lights_choice> lighting_chosen;
        std::function<std::vector<std::string>(const std::string& set)> model_names;
        /// What of a mesh of a set can be moved, and what it does in flight (not given: nothing
        /// moves). With `in_flight` it is asked only what the set gives something to do in flight:
        /// null for any other.
        std::function<std::shared_ptr<const supply::model_moves>(
            const std::string& set, const std::string& mesh, bool in_flight)>
            model_moves;
        /// The sprites the effects' pictures are cut from (null: the pack has none, or they
        /// are missing).
        std::shared_ptr<const screens::blow_art> sprites;
        std::string detail_text;
        /// What the attitude hold key says when it switches the hold on and off (empty: "Attitude
        /// hold on" and "Attitude hold off").
        std::string hold_on, hold_off;
        /// What the flight assist key says (empty: "Flight assist on" and "Flight assist off").
        std::string assist_on, assist_off;
        /// What the craft leash and the recall key say (empty: English).
        std::string leash, recall_on, recall_off, recall_failed;
        /// What the console says the first time in a fight that the turret fires by itself
        /// (empty: nothing).
        std::string gunner;
        std::string wingman;     ///< the same line for a fighter flying by itself
        std::string wingman_tug; ///< and for its taking the ship while a fighter is flown
        /// Called with the cockpit's ship after `on_end`: what the end of the fight put into the
        /// ship's stores is put into this one too, which a cockpit that stays hands back again.
        std::function<void(combat::ship_model&)> take_given;
        /// What the console says when the ship docks (empty: nothing is said).
        std::string docked;
        /// What the console says for a few frames when the view goes to each window of the
        /// layout (in its order; none: nothing is said).
        std::vector<std::string> window_views;
        /// The label of the view (`view_label` of the cockpit layout): the words for each view
        /// and whether the player has it on. Null: the game has none (the original games), and
        /// nothing is drawn.
        view_label_words view_words;
        std::shared_ptr<bool> view_label_on;
        /// The game's cinematic views (cameras outside the ship, `layouts/cinematic.json`) and what
        /// the player has chosen of them. Null (or no views): the fights have none, and the
        /// cinematic key does nothing. Only a fight of the wide world with a cockpit picture shows
        /// them.
        std::shared_ptr<const cinematic_layout> cinematic;
        std::shared_ptr<const cinematic_choice> cinematic_chosen;
        std::string frame_rate_text; ///< said with Alt-Z, before ten times the frames in a second
        /// What the pause menu asks of the cockpit as it closes.
        using pause_request = ::starspeed::games::screens::pause_request;
        /// The pause menu over this cockpit (empty: no pausing, and Escape leaves a practice fight
        /// at once).
        std::function<std::unique_ptr<screen>(std::shared_ptr<pause_request>, bool practice,
                                              bool no_save)>
            on_pause;
        /// The control layer now chosen, and a number that changes with the choice (may be empty).
        std::function<std::pair<int, controls::flight_controls_factory>()> controls_now;
        /// Told when the cockpit's keys have changed airplane control or the detail (may be empty).
        std::function<void()> on_toggle;
        /// The ship is in open space with no enemy (the cockpit of a ship adrift).
        bool empty = false;
        /// The word of the stage the game is at, which ends the names of the cockpit's tunes
        /// (`cues::flight_prefix`, `cues::fight_prefix`); without one, or with an empty word, the
        /// cockpit has no tune of its own.
        std::function<std::string()> music_stage;
        /// The ship in the spindrive: the cockpit with the stars rushing past for `drive_frames`
        /// game frames (the ship picking up speed from 10 toward 190), then `after_drive`'s screen
        /// replaces it.
        int drive_frames = 0;
        std::function<std::unique_ptr<screen>()> after_drive;
        /// Leaving the home base's bay: the line said as the cockpit appears (for a while), and,
        /// the doors (a picture of two panels) that slide apart over the view.
        std::string arrival_banner;
        /// A line put up as the cockpit appears (the name of a system just reached).
        std::string greeting;
        /// A line the console says again every twenty seconds while the cockpit stays, when it is
        /// quiet (empty: none).
        std::string reminder;
        /// The line that follows the one last said, asked for each time the console falls quiet out
        /// of a fight, until it is empty (none: only the greeting is said).
        std::function<std::string()> next_notice;
        std::shared_ptr<const content::image> doors;
        std::shared_ptr<const content::image> doors_full; ///< the same in full colour, if they are
        /// The star chart over the fight (Navigate): the chart, and a number it sets to 1 when the
        /// spindrive is asked for from it (2 for the emergency one).
        struct navigation {
            std::unique_ptr<screen> chart;
            std::shared_ptr<int> departure;
        };
        /// Opens the chart over the cockpit; `fighting` is in a battle, `no_save` where a fleet is
        /// closing (the chart then offers no save), `held` where a fleet that has the ship in the
        /// drive
        /// (`meet_in_warp`) refuses every journey the chart could ask for.
        std::function<navigation(const combat::ship_model&, bool fighting, bool no_save, bool held)>
            on_navigate;
        /// Makes `chart`, a star chart opened over the cockpit from elsewhere (what a script asked
        /// for), take its journeys as the chart `on_navigate` makes does: the cockpit hands its
        /// ship back as it sets out. Returns what it says of the departure, as
        /// `navigation::departure`; null where `chart` is no star chart.
        std::function<std::shared_ptr<int>(screen& chart, const combat::ship_model&, bool fighting,
                                           bool no_save, bool held)>
            adopt_chart;
        /// What the console says when the drive is asked for while a docking port holds the ship.
        std::string undock_first;
        /// The words of the readout that guides the pilot into a docking port.
        supply::port_readout_words port_words;
        /// What follows the docking line where the port holds the ship, "%s" for the name of the
        /// undock action's key or pad control (empty: nothing).
        std::string undock_hint;
        /// What follows that where the port can be boarded through, "%s" for the board action's key
        /// or pad control (empty: nothing), and what the console says where a fleet is near.
        std::string board_hint, board_refused;
        /// The words of the cockpit's hoist (`cockpit_layout::hoist`).
        supply::hoist_words hoist_words;
        /// Makes the room, entered by an entry (empty: its own place), that the board action opens
        /// over the cockpit while a port with one holds the ship, or that the hoist goes to.
        std::function<std::unique_ptr<screen>(const std::string& room, const std::string& entry)>
            on_board;
        /// A docking port by the body's id and the port's id on it.
        struct held_port {
            std::string body, port;
        };
        /// The port that holds the ship as the cockpit begins (none: the ship is free). Its
        /// docking is not told again.
        std::optional<held_port> start_held;
        /// Told, as the fight's ship is handed back, of the port that holds it (or of none), and
        /// of none as the port lets the ship go.
        std::function<void(const std::optional<held_port>&)> on_held;
        /// Told of the ship at a docking place of the system's bodies: `what` is 0 come within its
        /// approach, 1 docked, 2 left it; `body` is the body's id
        /// (`scenery_bodies_look::item::id`), `port` the port's id on it.
        std::function<void(int what, const std::string& body, const std::string& port)> on_docking;
        /// Told of a craft (or missile) launched (`launched`) or a recalled one back in its bay:
        /// its kind and its object in the fight.
        std::function<void(bool launched, int type, int index)> on_craft;
        /// Told of each tick of the cockpit's clock, once it has run: the frames it has run so far,
        /// whether one ran in the tick, and whether a fight is on.
        std::function<void(int frames, bool ran, bool fight)> on_clock;
        /// Told of each blow on the player's ship, once it is dealt, and of each enemy ship (or
        /// part of one) destroyed: its species, model and object in the fight. Only given where a
        /// script hears them: without them the step does nothing of the kind.
        std::function<void(const ship_blow&)> on_ship_hit;
        std::function<void(int species, int model, int index)> on_enemy_destroyed;
        /// Told of each named moment of a clip that the model of a body came to: the body's number
        /// and its id (`ship`, one of the system's, or empty), the clip, the movement that plays it
        /// (empty: none, or one without an id) and the moment.
        std::function<void(int index, const std::string& body, const std::string& clip,
                           const std::string& move, const std::string& mark)>
            on_mark;
        /// Where everything of the cockpit is, and the space it is drawn in (its pictures are that
        /// size).
        cockpit_layout layout = original_cockpit_layout();
    };
    /// The space of the cockpit's layout.
    core::layout_space layout() const override {
        return call_full() ? call_->talk()->layout() : assets_.layout.space;
    }
    /// The call held in the cockpit (null: none).
    live_call* call() const { return call_.get(); }
    /// Holds `call` in the cockpit (the one the hail key placed, or one a saved game held).
    void hold_call(std::unique_ptr<live_call> call);
    /// Whether a call has the whole screen.
    bool call_full() const { return call_ && call_->full_screen() && call_->talk(); }
    bool take_input_break() override { return std::exchange(input_break_, false); }
    /// The missiles in the store.
    int store_missiles() const { return missiles_; }
    /// The ship and its missiles as they are after what was done to them outside the cockpit (a
    /// talk's gifts and repairs, a trade).
    void take_ship_back(const combat::ship_holder& ship, int missiles);
    /// Whether the cockpit is in a step of its own: what is made for it then (a talk that takes its
    /// place, a page of a call) has the ship by the cockpit's own ways.
    bool stepping() const { return stepping_; }
    /// Whether the game has the ship as this cockpit has it: since the cockpit was made, or since
    /// `ship_lent` was told so, no step of the cockpit has changed its own.
    bool has_lent_ship() const { return lent_; }
    void ship_lent() { lent_ = true; }
    /// The window the 3D view is drawn in: the cockpit's, or the plain view without a cockpit
    /// picture.
    space3d::view_window scene_window() const;
    /// The focal length of a view `across` units wide (the whole picture's, for a craft's view):
    /// the layout's, made longer in proportion to the width where the layout gives one of its own.
    int focal_across(int across) const;
    /// The focal length of the flown views of the cockpit's window: the layout's, or, where the
    /// layout lets the player choose the field of view, the one that gives the field chosen.
    int view_focal() const;
    /// The window the target's display is drawn in.
    static space3d::view_window display_window(const cockpit_layout& layout);
    int target() const { return target_; }
    /// What the target's display shows now: the model and the turn it has got to (none: no target).
    std::optional<shown_target> target_shown();
    /// The spindrive's rush is on (the stars streaming past, no orders taken).
    bool driving() const { return drive_left_ > 0; }
    /// How far the ship's middle is from the mark of the docking port `port` in the fight's world,
    /// in units (none: no body placed there has that port).
    virtual std::optional<long long> distance_to_port(std::string_view /*port*/) const {
        return std::nullopt;
    }
    /// The docking port that holds the ship now (none: the ship is free).
    std::optional<assets::held_port> docked_at() const { return held_now(); }
    /// Puts the ship, at rest, in the port, which holds it from now on; its docking is not told.
    /// (False: this world has no such port.)
    virtual bool dock_now(const assets::held_port& /*port*/) { return false; }
    /// Has the model of a body of this world move as `order` says (this one moves none).
    virtual model_answer order_model(const model_order& order);
    /// The ship comes out of the spindrive into this cockpit: before anything else happens the view
    /// runs in from far off, the stars streaming, and the ship then stands still. No orders are
    /// taken meanwhile.
    void come_out_of_drive();
    bool coming_in() const { return coming_in_ > 0; }
    /// The ship coming out of the drive is not shown (a 3D scene is in its place): it stands at
    /// once, as at the end of its way in, the drive's fall unheard and no arrival shot noted.
    void come_out_at_once();
    /// Whether a fight may come in the cockpit: it was made with ships that may fight, holds a
    /// meeting or a warning, or holds a fight.
    bool may_fight() const { return armed_ || meeting_ || warning_ || holds_a_fight(); }
    /// The fleet is shown from the drop-out (the game's rule `meetings_show_the_fleet`): a meeting
    /// draws the ships, the radar and the target's mark, and the view running in from the drive
    /// does not hold the ships far off.
    void show_the_fleet() { fleet_shown_ = true; }
    /// How much of each star's push is drawn as a line now, in per cent (see
    /// `cockpit_layout::streak_sublight`).
    int streak_percent() const;
    /// Makes this cockpit the meeting with a fleet that does not attack, as the drive brings the
    /// ship near it: `line` is up for a few frames while the ship slows and takes no orders. The
    /// view has only the stars (the fleet is known by the target's display; there is no sight or
    /// radar). A key leads to `on_key`, and the passing of the moment to `on_timeout`.
    using next_fn = std::function<std::unique_ptr<screen>()>;
    /// `frames` is how long the moment lasts (`passing_frames` unless a fleet that may be hailed
    /// gives it longer, `hail_frames`).
    void pass_by(std::string line, next_fn on_key, next_fn on_timeout, int frames = passing_frames);
    /// Puts `line` on the cockpit's message line.
    void say(std::string line);
    /// Puts a script's line on the console at once, over what it shows (`starspeed.notice` with
    /// `now`). False: it cannot, as the line there is of the cockpit's end (a fight that leaves
    /// with it, the ship lost, the pod away).
    bool say_now(std::string line);
    /// Gives the ship back (its state, its craft, how the fight ended) for a screen that takes this
    /// cockpit's place from outside it; the cockpit is not shown again.
    void give_way() { end_fight(); }
    /// Whether the ship is in the drive or lost, or a craft or a probe is out: no automatic save is
    /// made then, of a page over the cockpit either.
    bool away() const { return underway() || craft_out() || hull_gone(); }
    bool passing() const { return passing_ > 0; }
    /// What a meeting that may be flown leads to (see `meet`).
    struct meeting_plan {
        next_fn on_hail; ///< the hail key (the probe's)
        /// Asked as the hail key is pressed, before `on_hail`: pays for the probe, and answers
        /// false where it cannot, when `no_probe_line` is said (if there are words) and the meeting
        /// goes on. Empty: the hail costs nothing.
        std::function<bool()> spend_probe;
        std::string no_probe_line;
        next_fn on_still; ///< the ship has stood still for the numbers' hold: the fleet's attack is
                          ///< rolled
        next_fn on_approach; ///< the ship has approached the fleet
        /// Put up when the ship approaches; the screen it leads to follows after `approach_frames`.
        /// With none the approach leads there at once.
        std::string approach_line;
        /// The fleet engaged the ship before the meeting (a warning in the drive that ended in
        /// it): kept with the meeting's state, for a save. The game decides what it changes.
        bool engaged = false;
    };
    /// Makes this cockpit a meeting with a fleet on a journey in which the ship may be flown (only
    /// its throttle: the stars show the speed). The ship stands still; `line` is up while it waits.
    /// The probe key hails the fleet. An approach (a rise in speed, see
    /// `fight_numbers::meeting_approach_gain`; a turn is none) leads to `on_approach`, and standing
    /// still for `fight_numbers::meeting_still_frames` to `on_still`. Needs the numbers'
    /// `meeting_still_frames` above 0.
    void meet(std::string line, meeting_plan plan);
    /// A meeting is on (`meet`).
    bool meeting() const { return meeting_; }
    /// What a meeting that is flown has come to, which a saved game keeps: the frames the ship has
    /// stood still, the frames left until an approach leads on (-1: none has been made), whether
    /// the ship has stood still for the hold, the ship's speed and its throttle, and the least
    /// speed of the frames the approach is measured from.
    struct meeting_state {
        int still = 0, approach_left = -1;
        bool stood = false;
        int speed = 0, throttle = 0, least = 0;
        bool engaged = false; ///< the plan's `engaged`
    };
    /// The meeting's state, or none where no meeting is on.
    std::optional<meeting_state> meeting_now() const;
    /// Puts a meeting (`meet` has been called) where a saved game had it.
    void restore_meeting(const meeting_state& state);
    /// What a warning of a fleet near, given in the drive, leads to (see `warn`).
    struct warning_plan {
        /// The hail: the ship drops out of the drive and hails the fleet (the probe key in the
        /// original games, the hail key in a meeting on a journey).
        next_fn on_probe;
        /// Asked once, as the hail is made: true when the fleet ignores it (the console says
        /// `ignored_line`, nothing is spent and the meeting goes on as if unasked, no more hails
        /// being taken). An empty `on_probe` takes no hail at all.
        std::function<bool()> hail_ignored;
        std::string ignored_line; ///< what the console says then (empty: nothing)
        /// Asked as the probe key is pressed, before `on_probe`: pays for the probe, and answers
        /// false where it cannot, when `no_probe_line` is said (if there are words) and the
        /// warning goes on. Empty: the probe costs nothing.
        std::function<bool()> spend_probe;
        std::string no_probe_line;
        next_fn on_engage; ///< the fleet engages: the ship drops out of the drive into the meeting
        next_fn on_passed; ///< the warning has run its time: the journey goes on
        /// The frame of the warning the fleet engages at (-1: it does not, and is passed).
        int engage_at = -1;
        /// Who is near (the species and the level of its fleet), kept for a save.
        int species = 0, level = 0;
        /// An open meeting (`meet_open`): the hail is the hail key's (by radio, as in a meeting
        /// held in the drive), and the probe key is left to launch a probe; false: the probe key is
        /// the hail, as the original games have it.
        bool hail_key = false;
    };
    /// Makes this cockpit, which must be in the drive (`assets::drive_frames` above 0), a warning
    /// that a fleet is near: the ship stays in the drive and the stars rush on for the drive's
    /// frames, `line` stays up and the klaxon (`cues::klaxon`, if the game has it) sounds every
    /// `klaxon_frames` while the warning lasts. The probe key leads to `on_probe`, the frame
    /// `engage_at` to `on_engage`, and the end of the drive's frames to `on_passed`; the klaxon
    /// stops with any of them. The drive's hum goes on as the steady note (the rush before it
    /// spun it up). The warning may be saved at, and paused.
    void warn(std::string line, warning_plan plan);
    /// A warning is on (`warn`).
    bool warning() const { return warning_; }
    /// How far a warning has run, which a saved game keeps, with who is near and when they engage.
    struct warning_state {
        int frames = 0; ///< frames of the warning run
        int engage_at = -1, species = 0, level = 0;
        /// Of a meeting on a journey, open or held in the drive: how long it lasts in all (frames;
        /// 0: not known, as in a save made before it was kept), and whether a hail has been made in
        /// it (a fleet that ignored it takes no more).
        int length = 0;
        bool hailed = false;
        /// Of a meeting held in the drive (`meet_in_warp`; its `length` is the frames it lasts in
        /// all).
        bool warp = false;
    };
    /// The warning's state, or none where no warning is on.
    std::optional<warning_state> warning_now() const;
    /// Puts a warning (`warn` has been called) where a saved game had it: as far run.
    void restore_warning(const warning_state& state);
    /// Makes this cockpit, which must be in the drive (`assets::drive_frames` above 0, the frames
    /// of the meeting), the meeting with a fleet that a journey in the flow of `journey_meetings`
    /// has: the ship stays in the drive, the view is the rush of the stars with none of the fleet's
    /// ships in it, and the target's display shows one of them turning (when the cockpit has a
    /// fleet in its table). Nothing is flown. `line` stays up, the klaxon sounds as in a warning,
    /// and the chart (which refuses every journey while the fleet is near, and does not save: a
    /// save there would not keep the meeting), the pause and the save keys answer as in a warning.
    /// The hail key (the probe key does nothing) is the hail, by radio: it costs nothing and is
    /// made once. A fleet that answers it (a plan with an `on_probe` whose `hail_ignored` says no)
    /// takes the ship out of the drive to `on_probe`; otherwise the console says `ignored_line` and
    /// the ship stays in the drive, the meeting going on to its end. The frame `engage_at` leads to
    /// `on_engage` (the ambush), and the end of the drive's frames to `on_passed` (the fleet lets
    /// the ship go). Saved at, as a warning is (`warning_now`: the frames run, and whether the hail
    /// was made).
    void meet_in_warp(std::string line, warning_plan plan);
    /// This cockpit, a rush of the drive, carries on a drive that was running in the cockpit before
    /// it (a meeting held in the drive that has let the ship go): its hum goes on as the steady
    /// note, and the stars are at their rush from the first frame.
    void continue_drive();
    /// The target's display shows nothing (the fleet is not scanned).
    void leave_target_empty() {
        target_ = -1;
        still_target_.reset();
    }
    /// A meeting with a fleet on a journey is on, held in the drive (`meet_in_warp`) or open
    /// (`meet_open`).
    bool journey_meeting() const { return open_meeting_ || warp_meeting_; }
    /// A meeting is held in the drive (`meet_in_warp`).
    bool warp_meeting() const { return warp_meeting_; }
    /// Makes this cockpit, which is not in the drive, an open meeting with a fleet: the ship is
    /// flown as in any cockpit, with nothing held (the turn, the throttle, the thrusters, the
    /// weapons, the chart, the pause and the rest answer as everywhere), `line` is put up again
    /// whenever the console falls quiet, and the plan leads on: the probe key at once to
    /// `on_probe` (the cockpit's own probe is not launched), the frame `engage_at` of the
    /// `frames` to `on_engage`, and the end of the `frames` to `on_passed`. The meeting may be
    /// saved at (`warning_now` says how far it has run).
    void meet_open(std::string line, warning_plan plan, int frames);
    /// An open meeting is on (`meet_open`).
    bool meeting_open() const { return open_meeting_; }
    /// How often the klaxon of a warning sounds: once a second.
    static constexpr int klaxon_frames = 15;
    /// How long a line of an approach is up before what it leads to follows: two seconds.
    static constexpr int approach_frames = 30;
    static constexpr int hail_frames = 150; ///< ten seconds
    static constexpr int passing_frames = 60, passing_speed = 180, passing_throttle = 110,
                         passing_top_speed = 200;
    /// The speed the ship's throttle is set to.
    std::int16_t throttle() const { return throttle_.target; }
    /// The graphics detail: 3 (the most) down to 1.
    int detail() const { return passing_ > 0 ? 3 : assets_.detail ? *assets_.detail : 3; }
    /// How far back along the way in the view still is with `frames_left` (1 to `coming_in_frames`)
    /// to be drawn.
    static constexpr int coming_in_frames = 40, coming_in_speed = 190, coming_in_low_speed = 10;
    static constexpr int coming_in_distance(int frames_left) {
        return (frames_left - 1) * (0x7FFF / coming_in_frames);
    }
    /// The missiles left in the ship's store (one for every kind).
    int missiles() const { return missiles_; }
    /// What the blasters of a craft have to fire with (0 to 0x800).
    int blaster_charge() const { return blaster_charge_; }
    /// How the fight stands: won (the enemy cleared), paid off (a demand met) or lost.
    combat::fight_end ended_as() const {
        return paid_  ? combat::fight_end::paid
               : won_ ? combat::fight_end::won
                      : combat::fight_end::lost;
    }

    screen_action update(screen_context& ctx) override;
    void draw(screen_context& ctx) override;
    bool captures_mouse() const override { return !call_full() && !pointer_free(); }
    /// Whether the pointer is free to point at the cockpit's hoist: at the ship's own controls with
    /// no fleet near, while a docking port holds the ship or the player holds `flight.point`.
    bool pointer_free() const;
    std::optional<std::pair<int, int>> take_pointer_place() override;
    /// (With Shift Escape is the pod's key: see the session.)
    bool uses_escape() const override { return practice_ || call_full() || can_pause(); }
    /// (A page waits for the same moments as the pause does.)
    bool takes_pages() const override { return can_pause(); }
    /// (What a script asked for is opened only over a cockpit with no fight on, as a page is.)
    bool takes_requests() const override { return can_pause() && !holds_a_fight() && !call_; }
    /// (At rest alone, whatever the game says of where it may be saved: with no fleet about, no
    /// craft or probe out and no drive.)
    void ask_to_save() override;
    /// A fight is on from the first shot (the ships of another species have turned on the ship, or
    /// it on them), or from the moment the attack is decided (a fleet's warning has started its
    /// countdown, or a meeting has a frame it engages at), until it has ended or is called off; a
    /// practice fight is one from its start. A cockpit whose ships keep the peace, or an empty one,
    /// holds none.
    bool holds_a_fight() const override;
    bool is_a_cockpit() const override { return true; }
    std::uint64_t run_hash() const override { return sim_->hash(); }
    /// Whether it is a practice fight.
    bool practice() const { return practice_; }
    /// Whether no game is saved or loaded now, as there is fighting.
    bool save_refused() const;
    screen_action open_page(screen_context& ctx, std::unique_ptr<screen> page) override;
    /// The engine room of the ship in this cockpit, as the room's key opens it (null: not now, or
    /// the game has none). It goes over the cockpit, or over what is over that.
    std::unique_ptr<screen> engine_room();

    /// The instruments as they read now, but for the fuel (which is the ship's cargo's to say).
    instrument_readings instruments() const;
    /// What the compass dial reads now (no place chosen: not `chosen`): only a world whose camera
    /// is in whole numbers has a compass (the wide one); any other reads no place.
    virtual compass_reading compass_reading_now() const { return {}; }
    /// Where the cockpit's view has the flight path marker now: none where the layout has none,
    /// the fight is not a wide one or the ship is almost still.
    virtual std::optional<flight_path_place> flight_path_now() const { return std::nullopt; }
    /// Lets another see this cockpit for as long as it exists.
    std::weak_ptr<combat_screen* const> watch() const { return self_; }

    /// The fight as the screen sees it, whatever its kind.
    const combat::fight_sim& sim() const { return *sim_; }
    const flight::starfield& stars() const { return stars_; }
    /// The specks of dust round the ship.
    const flight::dust& ship_dust() const { return dust_; }
    /// How many game frames the fight has run.
    int frames() const { return frames_; }
    /// How far the picture is moved now by a blow in the wide world, in pixels to the right and
    /// down ((0, 0): not moved; always so in a world whose blows do not shake it).
    virtual std::pair<int, int> impact_shake_offset() const { return {0, 0}; }
    /// The ship of the original games, as the fight holds it. A ship of another shape has none:
    /// asking for it throws `std::logic_error` (ask `ship_model`).
    const combat::ship_systems& ship() const {
        if (!ship_.systems())
            throw std::logic_error("the ship is of the game's own shape: ask for its model");
        return *ship_.systems();
    }
    /// The ship, whatever shape it is.
    const combat::ship_model& ship_model() const { return *ship_; }
    /// Whether the ship's hull is worn to nothing and it is breaking up: the fight takes no more
    /// orders, and the cockpit is left when the burst has been seen.
    bool exploding() const { return dying_ >= 0; }
    /// How many game frames the breaking up is shown for.
    static constexpr int death_frames = 48;
    /// The game's clock misses one simulation tick in this many (as the original's does on a
    /// 70 Hz display).
    static constexpr int clock_skip_ticks = 7;
    int hits_taken() const { return hits_; }
    /// The radar as the cockpit draws it (its range, which the ship's fittings may lengthen).
    const flight::radar& radar() const { return radar_; }
    bool won() const { return won_; }
    /// The line the fight shows under the view (the end of it says what became of the enemy).
    const std::string& banner() const { return banner_; }
    /// The line the cockpit's message bar shows now (empty: none).
    std::string message_line() const;

protected:
    /// What makes the fight of the screen's world, with the generator it is given.
    using fight_maker = std::unique_ptr<combat::fight_sim> (*)(const assets&, core::rng*);
    /// The screen of a world is made with the fight of that world; it calls `start` last.
    combat_screen(assets a, core::shared_rng chance, fight_maker make);
    /// What the cockpit does as it is made, once the screen of its world is: the cockpit set up and
    /// the fight begun. (The world's hooks are called from here: so it is not done by this
    /// constructor.)
    void start();
    /// What the fight of the assets is made with.
    static combat::environment fight_environment(const assets& a, core::rng* rng);

public:
    // ---- views from outside ----------------------------------------------------------------
    //
    // A world may show the fight from cameras outside what is flown (the wide world's cinematic
    // views and the shots that come by themselves: see `wide_combat_screen`). It is drawing only.
    // Where a world has none, these do nothing.

    /// The views the cinematic key goes through from what is flown now (indices into the layout's
    /// views; empty where there are none).
    virtual std::vector<int> cinematic_cycle() const { return {}; }
    /// The view shown now (an index into the layout's views), or -1: the ordinary view.
    virtual int cinematic_shown() const { return -1; }
    /// The view shown came by itself.
    virtual bool cinematic_automatic() const { return false; }
    /// A look-only view is shown: the flying and fighting keys do nothing.
    virtual bool cinematic_looks_only() const { return false; }
    /// Shows the view `index` where it can be shown now (see `wide_combat_screen`); returns whether
    /// it is shown.
    virtual bool show_cinematic(int /*index*/, bool /*automatic*/ = false) { return false; }
    /// Back to the ordinary view (or what was flown). Does nothing where none is shown.
    virtual void end_cinematic() {}
    /// What the cinematic key does: the first view of the cycle, then each next, then the ordinary
    /// view again after the last (and nothing where the cycle is empty).
    virtual void next_cinematic() {}
    /// The picture is the world from a camera outside what is flown (a cinematic view, the free
    /// camera or photo mode): no cockpit is drawn.
    virtual bool view_outside() const { return cinematic_shown() >= 0; }
    /// The view outside is one flown from by hand (the free camera, live): a call that rings is
    /// still told of over it, and may be answered.
    virtual bool shows_ringing_outside() const { return false; }
    /// What the player's input asks of a free camera in this tick (taken whether one is shown or
    /// not, before the cockpit's step).
    virtual void take_view_input(const input::input_state& /*in*/) {}
    /// Photo mode can be entered from the cockpit as it stands (the Pause menu offers it).
    virtual bool photo_possible() const { return false; }
    /// In photo mode: the update is the photo mode's own, and nothing else of the cockpit runs
    /// (none: the cockpit goes on as ever).
    virtual std::optional<screen_action> hold_for_photo(screen_context& /*ctx*/) {
        return std::nullopt;
    }
    /// A flying key or order (the throttle, a launch, a turn) was given: it ends a shot that came
    /// by itself.
    virtual void note_flying() {}
    /// Sets (or not) the blow the viewer's own body shows in a view from outside, from what struck
    /// it.
    virtual void flash_cinematic_viewer(int /*victim*/, bool /*shield*/) {}
    /// `what` has happened (`body`: the scenery body a docking is at, where it matters), for the
    /// shots that come by themselves.
    virtual void note_cinematic_event(cinematic_event /*what*/, int /*body*/ = -1) {}
    /// What the automatic shot shown is for (none: none is shown, or one begun by
    /// `show_cinematic`).
    virtual std::optional<cinematic_event> cinematic_shot_event() const { return std::nullopt; }
    /// The stars and the specks of dust of the last view whose sky was drawn, as they were placed
    /// (for tests).
    virtual const std::vector<flight::sky::mark>& drawn_stars() const = 0;
    virtual const std::vector<flight::dust::speck>& drawn_dust() const = 0;
    /// Tells `assets::on_docking` of the docking place of the body of scenery at `body` (only a
    /// world with scenery bodies has one).
    virtual void tell_docking(int /*what*/, int /*body*/, int /*port*/) const {}

protected:
    /// Puts the enemy colours of ships that are fading from sight at their levels.
    void fade_enemy_colours();
    void frame();
    /// The movement of what is flown (the speed toward the throttle, the heading from the turns).
    virtual void move_flown() = 0;
    /// What the game's clock does between frames, and the sounds it asked for.
    void run_clock(screen_context& ctx);
    /// Each tick of the fight's clock (whether a frame runs in it or not), and the end of the step
    /// of each update.
    virtual void clock_ticks() {}
    virtual void stepped() {}
    /// What the console says as the ship docks at body `body` of the fight.
    virtual std::string docked_line(int /*body*/, int /*port*/) const { return assets_.docked; }
    /// The docking port that holds the ship, and letting it go (false: none holds it). Only a
    /// world with scenery bodies has ports.
    virtual std::optional<assets::held_port> held_now() const { return std::nullopt; }
    virtual bool release_port() { return false; }
    /// The room, and its entry, that the port holding the ship is boarded through (none: no port
    /// holds it, or it has no room).
    virtual std::optional<std::pair<std::string, std::string>> boarding_room() const {
        return std::nullopt;
    }
    screen_action step(screen_context& ctx);
    /// Why the pilot may not leave the helm by the hoist now (empty: they may).
    std::string hoist_refusal() const;
    /// Whether the hoist is asked for by its key, or on a pad by the board action's button.
    bool hoist_asked(const screen_context& ctx, const controls::flight_orders& asked) const;
    /// The hoist asked for in the drive, or as a fleet comes near: the console says why not.
    void refuse_hoist_away(screen_context& ctx);
    /// The hoist is asked for, or clicked: the room it goes to, opened over the cockpit, or null
    /// (not asked for, or refused, which the console says).
    std::unique_ptr<ui::screen> take_hoist(screen_context& ctx, controls::flight_orders& asked);
    /// The frame and the name of the hoist while the free pointer is on it.
    void draw_hoist_pointed(screen_context& ctx);
    bool point_held_ = false;       ///< `flight.point` is held
    bool pointer_was_free_ = false; ///< (for the pointer to be put in the view as it is let go)
    screen_action drive_hit_step(screen_context& ctx);
    /// What a change of view sounds like: silence, then the engines of what is flown if it is
    /// moving.
    void view_sound();
    /// The engines starting up or falling quiet.
    void engine_sound(int before, int after);
    /// A frame of the pod's end (the ship's world stands still, the pod goes on).
    void pod_frame();
    void draw_cockpit_sight(render::renderer& r, int mx, int my, int eye, int range);
    /// The bracket (or the layout's own mark) on the chosen target, wherever the view puts it.
    virtual void draw_target_bracket(render::renderer& r, const render::view& window, int cx,
                                     int cy) = 0;
    /// The model of the target display, turned by `heading`, given its turn unrounded as well for
    /// the painters of meshes (the wide world's screen does; the original games' leave it out).
    virtual void turn_target_model(present::draw_object& /*model*/,
                                   std::uint16_t /*heading*/) const {}
    /// The layout's mark on the chosen target in the turret's view (a world that has such marks).
    virtual void draw_turret_mark(render::renderer& /*r*/, const render::view& /*window*/,
                                  const space3d::view_window& /*scene*/, int /*focal*/) {}
    /// What the panel's instruments show now.
    cockpit_compositor::panel_readings panel_readings() const;
    void draw_scene(screen_context& ctx);
    /// The view as this picture shows it (all of the screen's picture but its palette): the view
    /// flown from, unless the world shows it otherwise.
    virtual void draw_view(screen_context& ctx) { draw_flown_view(ctx); }
    /// The cockpit (or the craft's panel) with the view flown from and what is over it.
    void draw_flown_view(screen_context& ctx);
    /// The layout's own mark on the target goes under the sight (the original games' bracket goes
    /// over it).
    virtual bool mark_under_sight() const { return false; }
    void apply_palettes(screen_context& ctx);
    void draw_missile_scene(screen_context& ctx);
    /// The view out of a craft that points as `look` says.
    static space3d::mat3 view_of(const space3d::trig& t, const flight::attitude& look);
    void draw_objects(int eye, const flight::attitude& look, const space3d::view_window& window);
    /// The same into `pixels`, `stride` bytes to a row.
    virtual void draw_objects_into(std::uint8_t* pixels, int stride, int eye,
                                   const flight::attitude& look,
                                   const space3d::view_window& window) = 0;
    /// The frame's view (what the game frame shows from the eye, taken when the frame has run; each
    /// world keeps its own) is to be taken again.
    bool view_stale_ = true;
    /// The view the objects are seen in as the screen now is: from which craft, how it points and
    /// over what part of the picture. None while no objects are shown.
    struct scene_eye {
        int eye = 0;
        const flight::attitude* look = nullptr;
        space3d::view_window window;
    };
    std::optional<scene_eye> eye_now() const;
    /// Whether the view comes from the craft that has gone from the ship (or from the ship, as its
    /// missile hits).
    bool shows_missile_scene() const;
    /// The eye the frame's view was taken from (-1: none was).
    virtual int frame_view_eye() const = 0;
    /// Takes the frame's view from `from`, as the frame has run (the fight's own look, which counts
    /// down what it counts, with the rays drawn).
    virtual void take_frame_view(const scene_eye& from) = 0;
    /// A view from outside what is flown that is shown now (none: the view flown from).
    virtual std::optional<scene_eye> outside_eye() const { return std::nullopt; }
    /// The chosen target as the display shows it; `settled` says the fight itself may change doing
    /// so (otherwise a copy of it does).
    virtual shown_target target_now(bool settled) = 0;
    /// Takes the frame's view and the target's picture once the frame has run, so that drawing
    /// changes nothing.
    void settle_view();
    void draw_missile_gauges(const cockpit_layout::missile_place& place, int slot,
                             cockpit_view* full);
    /// The slot in `layout.crafts` (and `assets.craft_art`) of the craft the view comes from, or
    /// -1 where the plain missile's panel is the place.
    int craft_slot() const;
    void fly_missile(int index);
    void leave_missile(bool heard = true);
    /// Notes where the turret aims, as the view goes from it.
    void leave_turret();
    void next_view();
    /// The view goes to the next window of the ship (the first, after the last), where the layout
    /// has windows and the ship is flown (a world with windows: the wide one).
    virtual void next_window() {}
    /// Gives the fight the window the view looks out of (only what is drawn follows it), and
    /// starts the dust anew where the eye has jumped.
    virtual void sync_window() {}
    /// Whether the view is the pilot's own, out of the front; and turns it there.
    virtual bool looks_ahead() const { return true; }
    virtual void look_ahead() {}
    void fire_turret();
    /// A volley of the turret by its barrels' rules, `gun` counting which barrel is next, each
    /// bolt made by `bolt(slot, heavy)`. True when a bolt was made.
    bool fire_volley(const combat::turret_barrels& turret, int& gun,
                     const std::function<void(int, bool)>& bolt);
    /// What the world does in a frame just before the fight's step, given what the step is told
    /// (`in`, which it may add to): a world with minds of the ship's runs them here.
    virtual void before_step(combat::frame_input& /*in*/) {}
    /// The ship's top speed follows what the engines give.
    void apply_engines();
    /// The game's top speed as a percent of the engines' power.
    virtual int speed_percent() const = 0;
    /// Told that the ship's parts turn it at `percent` of its own rate, and drive it at `percent`
    /// of its engines' push (a world that moves the ship by them).
    virtual void turn_percent_set(int /*percent*/) {}
    virtual void drive_percent_set(int /*percent*/) {}
    /// A speed in the engines' power (the slider's units) at a percent, to the nearest.
    static int in_power(long long speed, int percent);
    void recharge_weapons(int ticks);
    void probe_arrives();
    bool underway() const;      ///< in the drive, going into it or coming out of it
    bool craft_out() const;     ///< a craft is flown or a probe is out
    bool probe_flying_ = false; ///< a probe has left and has not yet arrived
    /// What the pilot asks for, but for the weapons the game leaves out.
    controls::flight_orders orders_of(const screen_context& ctx);
    /// The save key in the drive: answered with the refusal line. @return whether it was asked.
    bool refuse_save_underway(screen_context& ctx);
    /// The drive is asked for: whether a trap in it went off instead.
    bool drive_trap_springs();
    /// The turns asked for are made (and remembered for the stars).
    void turn_flown(flight::attitude& look, const flight::turn_rates& rates);
    /// A game frame's turn by what the mouse has moved since the last.
    virtual void steer() = 0;
    int engines_ = -1;                             ///< what `apply_engines` last gave
    int drive_percent_ = 100, turn_percent_ = 100; ///< and the percents it gave them at
    /// The attitude hold's key (Alt-H) and the flight assist's (Alt-B): a world with a hold or a
    /// flight assist switches it and says so.
    virtual void toggle_hold() {}
    virtual void toggle_assist() {}
    /// Whether the ship is flown by thrust with the flight assist off (the throttle is then the
    /// engines' setting, and the ship's speed along its nose is not it).
    virtual bool assist_off() const { return false; }
    int thrust_throttle_ = 0; ///< the throttle the engines' note last followed (thrust only)
    /// Whether the ship is flown by thrust: a fight in the wide world with thrust in its numbers
    /// (the throttle is then a setting of the engines, not the ship's speed).
    virtual bool thrust_fight() const { return false; }
    /// Whether the world's blows shake the picture on both axes (`take_impact`, `start_shake`).
    virtual bool world_blows_shake() const { return false; }
    /// How much the thrusters are used now (thousandths; 0 in a world with none).
    virtual int thruster_use() const { return 0; }
    /// The thrusters' dial: its needle follows their use (a frame of it; a world with thrusters),
    /// and what it shows (thousandths; 0 in a world with none).
    virtual void ease_thrust_needle() {}
    virtual int thrust_needle() const { return 0; }
    /// The view flown from is seen from an eye that is free of the ship (it does not shake).
    virtual bool seen_from_free_eye() const { return false; }
    int view_height() const;
    void shake_screen(render::renderer& r, int pixels);
    /// A blow of a world that keeps them (the wide one): the shake it starts and the sound of a
    /// scrape. (Nothing in a world with none.)
    virtual void take_impact(int bits, const combat::impact* blow) { (void)bits, (void)blow; }
    /// Starts a shake of `amplitude` pixels on both axes whose first jolt goes the way the signs
    /// say (a world whose blows shake so: `world_blows_shake`).
    virtual void start_shake(int amplitude, int sign_x, int sign_y) {
        (void)amplitude, (void)sign_x, (void)sign_y;
    }
    /// What is left of that shake goes a frame on; the gap until a scrape sounds again does too.
    virtual void shake_ages() {}
    virtual void scrape_ages() {}
    /// The ship breaking up shakes the picture (a world whose blows shake it).
    virtual void explosion_shake() {}
    /// A direction felt in the ship's own axes, in the axes of the view that is looked out of.
    virtual std::array<std::int32_t, 3>
    felt_in_view(const std::array<std::int32_t, 3>& ship_axes) const {
        return ship_axes;
    }
    /// Puts the view's label over the view, starting at (`x`, `y`) of the space: nothing in a game
    /// without it, where the player has it off, or in a craft's view. `big` is the game's own
    /// font.
    virtual void draw_view_label(render::renderer& /*r*/, const content::font& /*big*/, int /*x*/,
                                 int /*y*/) {}
    /// Takes the frame's blows from the fight: ages and shows them, marks the window, shakes (a
    /// world that keeps its blows: the wide one).
    virtual void show_strikes() {}
    /// What the blows did, over the view drawn from `eye` in `window`.
    virtual void draw_hit_effects(render::renderer& /*r*/, int /*eye*/,
                                  const space3d::view_window& /*window*/) {}
    void draw_radar(render::renderer& r, int eye, int x0, int y0, bool in_cockpit, int w = 0,
                    int h = 0);
    /// The marks of the radar seen from `eye`, on its rings.
    virtual void draw_radar_contacts(flight::radar_canvas& canvas, int eye) = 0;
    void refresh_lights();
    /// Puts the layer of meshes on `target` (which draws on the cockpit's picture) if the
    /// presentation draws meshes; `fresh` empties it, otherwise what was drawn on it is kept.
    void use_mesh_layer(present::paint_target& target, bool fresh);
    /// While a picture is made to be saved: the pixels to a unit its meshes are drawn at, with
    /// their edges smoothed (0: the screen's own).
    int picture_per_unit_ = 0;
    void draw_target_model();
    void draw_target_model_into(std::uint8_t* pixels, int stride);
    void draw_target_hull(render::renderer& r);
    assets assets_;
    core::shared_rng rng_;
    std::unique_ptr<combat::fight_sim> sim_;
    flight::attitude attitude_;
    flight::throttle throttle_;
    int frame_clock_ = 0, clock_skip_ = 0, fire_clock_ = 0, gun_ = 0, hits_ = 0;
    int fire_delay_ = 0; ///< the delay of the shot the fire clock counts down (the gun's meter)
    int frames_ = 0;     ///< game frames so far (the sight blinks on them)
    /// The frames run (the fight's and the breaking up's), for the window alone: never saved,
    /// never hashed, read by nothing in the game.
    std::uint64_t frames_made_ = 0;
    flight::starfield stars_;
    flight::radar radar_;
    flight::palette_blink blink_; ///< the blinking colours (13, 16, 17, 18), stepped every tick
    flight::palette_cycle glow_;  ///< the red glow along the cockpit's lights
    /// The cockpit picture with the lights painted in, and what colour each light has now.
    std::vector<std::uint8_t> panel_;
    std::vector<std::uint8_t> light_now_;
    std::uint16_t target_spin_ = 0; ///< how far the target in the display has turned
    /// Below the most detail the target's display holds one picture until it is drawn afresh.
    std::optional<shown_target> still_target_;
    void step_detail();
    /// A frame of the other fleet going by: only the ship's speed, the stars and the target's
    /// display move.
    void passing_frame();
    int passing_ = 0; ///< frames of it left
    /// A meeting that is flown: the frames' watch for an approach or standing still, and the screen
    /// step.
    bool meeting_ = false;
    meeting_plan meeting_plan_;
    std::vector<int> meeting_speeds_; ///< the speeds of the last frames
    int meeting_still_ = 0;           ///< frames the ship has stood still
    int meeting_frames_ = 0;          ///< frames the meeting has been held
    int meeting_approach_left_ = -1;  ///< frames until an approach leads on (-1: none has)
    bool meeting_stood_ = false;      ///< the ship has stood still for the hold
    void watch_meeting(int speed);
    screen_action meeting_step(screen_context& ctx);
    /// A warning in the drive (see `warn`): its plan and line, the frames it has run, the
    /// klaxon's voice (0: none), and whether the drive's hum goes on from a rush before it.
    bool warning_ = false;
    warning_plan warning_plan_;
    std::string warning_line_;
    int warning_frames_ = 0;
    /// The warning is a meeting held in the drive (see `meet_in_warp`): the sim is not run, the
    /// ships of the fleet are not drawn, and the target's display turns.
    bool warp_meeting_ = false;
    /// The ships of the table are drawn in the view (not while the ship is passed by a fleet, or
    /// held in the drive in a meeting, unless the fleet is shown).
    bool ships_in_view() const { return (passing_ == 0 && !warp_meeting_) || fleet_shown_; }
    /// A frame of a meeting held in the drive: the stars, the target's turn and the clock.
    void warp_frame();
    /// A meeting on a journey (held in the drive, or open) goes on while a page is over the
    /// cockpit, the chart or a file dialog or the Settings among them, and stands still only while
    /// the pause menu is up: on coming back, the ticks the page was over it are counted into the
    /// meeting's time, as the frames they would have run (the world of a meeting is not run; only
    /// its clock is). `from_pause` says the page was the pause menu, whose time is not.
    void count_time_covered(const screen_context& ctx, bool from_pause);
    /// Time went by with something else over the cockpit (a page, the pause) since the last update.
    virtual void time_was_covered() {}
    /// The start of each update; and, at its end, the steps of the views from outside (as the
    /// cockpit goes on) and their end (as a page opens or the cockpit is left).
    virtual void update_begins() {}
    virtual void step_outside_views() {}
    virtual void left_or_covered() {}
    /// The shot of the ship's loss is shown (seen out as the ship breaks up).
    virtual bool loss_shot_shown() const { return false; }
    std::uint64_t last_tick_ =
        0; ///< the game's tick (`screen_context::tick`) at this cockpit's last update
    /// (Only a world whose view has a label: the wide one.)
    virtual void track_forward_view() {}
    /// An open meeting (see `meet_open`): the plan and line are `warning_plan_` and
    /// `warning_line_`; it began at frame `open_start_` of `frames_`, and lasts `open_frames_`.
    bool open_meeting_ = false;
    int open_start_ = 0, open_frames_ = 0;
    int open_beat_ = -1;       ///< the second of the meeting the klaxon last sounded in
    bool open_hailed_ = false; ///< a hail has been made in the open meeting (a fleet that ignores
                               ///< it is hailed once)
    /// What an open meeting asks of this step: the hail, the engaging, the end of its time.
    std::optional<screen_action> open_meeting_step(screen_context& ctx,
                                                   controls::flight_orders& asked);
    audio::voice_id klaxon_voice_ = 0;
    bool drive_goes_on_ = false;
    screen_action warning_step(screen_context& ctx);
    /// The klaxon falls silent (a short fade).
    void stop_klaxon(screen_context& ctx);
    next_fn passed_key_, passed_by_;
    /// Puts what is flown at the middle of space, level and standing.
    void go_to_origin();
    /// What the ship has turned since the last frame, for the stars.
    int turned_yaw_ = 0, turned_pitch_ = 0, turned_roll_ = 0;
    bool won_ = false;
    bool paid_ = false; ///< the fight was ended by meeting a demand
    bool ends_with_banner_ =
        false; ///< the fight is over and says so: it ends when the line has been up
    bool stays_after_win_ = false;
    bool settled_ = false;      ///< what the win left has been taken stock of
    void end_fight();           ///< hands the ship's state (and, once, a win) back
    void tell_of_hostilities(); ///< calls `on_hostilities` once there has been shooting
    bool armed_ = false;        ///< it was made with ships that may fight (`on_hostilities` given)
    bool hostile_ = false;      ///< there has been shooting (`on_hostilities` was called)
    void hold_end_told(bool hold); ///< `assets::hold_end_told`, where it is given
    bool fight_done_ = false;      ///< the fight has ended (or the cockpit given up its ship)
    /// Keeps the cockpit's tune playing, a game's that has one: the flight's, or the fight's while
    /// a fight is on. It is begun, a second after what played before it has been faded, as the
    /// cockpit comes up, as a fight begins or ends, and whenever something has ended it.
    void step_music(screen_context& ctx);
    std::string music_;           ///< the tune the cockpit wants (empty: not chosen yet)
    bool music_of_fight_ = false; ///< it is the fight's
    int music_wait_ = 0;          ///< ticks until it starts (0: none is about to)
    void settle_win(); ///< in a cockpit that stays: takes stock of a win as soon as it is one
    bool over_ = false;
    /// Whether the cockpit is taking orders, so that it can be paused.
    bool can_pause() const;
    std::shared_ptr<assets::pause_request> paused_; ///< a pause menu was opened over this cockpit
    assets::pause_request::choice chosen_ =
        assets::pause_request::choice::none; ///< what it asked on closing
    int controls_serial_ = 0;
    bool practice_ =
        false; ///< a practice fight: Escape leaves it, and the cockpit's other pages are shut
    combat::ship_holder ship_;
    std::string banner_;
    int banner_clock_ = 0; ///< frames left to show `banner_`
    /// The name of the window the view has gone to, over the line for 1.5 seconds and not over a
    /// warning's; the line under it goes on running and is there again when the name has gone.
    std::string view_line_;
    int view_clock_ = 0;
    static constexpr int view_line_frames = 22; ///< a second and a half
    int reminder_clock_ = 0;                    ///< frames since the reminder was last said
    int target_ = -1;                           ///< index of the chosen enemy ship, or -1
    /// Rounds left of each launchable weapon (stand-ins: the original takes them from the ship's
    /// stores) and the tick the last was launched.
    flight::attitude missile_attitude_; ///< where the missile being flown points
    std::optional<flight::attitude>
        turret_aim_; ///< how the turret aimed when it was last looked from
    flight::throttle missile_throttle_;
    flight::starfield missile_stars_; ///< the stars across the missile's wide view
    std::vector<std::uint8_t> missile_panel_;
    std::vector<std::vector<std::uint8_t>> craft_panels_; ///< the crafts' own, where they have one
    int flash_object_ = 0; ///< the missile that hit, for the instruments during the white-out
    int flash_clock_ = 0;
    int system_name_clock_ =
        0; ///< frames the name of the system last hit stays on the missile's panel
    /// The pod's end: 0 to 2 are the three stretches of it (3, 7 and 3 times the frame ticks of
    /// frames), -1 when it has not begun; `pod_done_` when it has run out.
    int pod_phase_ = -1, pod_frames_ = 0;
    bool pod_done_ = false;
    int pod_ = -1; ///< the body of the escape pod launched (-1: none was)
    /// The frames since the ship broke up (-1: it has not), the bursts of it, and whether this
    /// fight has said that the hull was hit and that it is low.
    int dying_ = -1;
    bool hull_hit_told_ = false, hull_low_told_ = false;
    /// The ship, if it is one with a hull (else null).
    const combat::declared_ship* hulled_ship() const;
    bool hull_gone() const;
    /// Whether the escape pod is away: what becomes of the ship no longer ends the game.
    bool pod_away() const;
    /// The console's lines for a hit that has just worn the hull.
    void tell_of_the_hull();
    void begin_explosion();
    /// What the world adds as the ship begins to break up (its bursts, and a view of it).
    virtual void explosion_begins() {}
    /// A frame of the bursts of the ship breaking up (`dying_` frames since it began).
    virtual void death_bursts_step() {}
    screen_action death_step(screen_context& ctx);
    void death_frame();
    /// The bursts of the ship breaking up, over the view in `window`.
    virtual void draw_death(render::renderer& /*r*/, const space3d::view_window& /*window*/) const {
    }
    /// The undock action's control by name, as of the last step: the pad's where a pad was used
    /// last (empty: it has none).
    std::string undock_control_;
    std::string board_control_; ///< and the board action's
    /// The docking line of a port that holds the ship, with how to undock, so that it can be
    /// said again (empty: none said).
    std::string held_line_;
    /// The docking line of a body's port, and where the port holds the ship how to undock and to go
    /// aboard, which is then kept as the held line.
    std::string docked_words(int body, int port);
    /// The body and the port that held the ship as it began here, until that is said.
    std::optional<std::pair<int, int>> began_held_;
    std::unique_ptr<screen> probe_next_, probe_chart_;
    std::unique_ptr<live_call> call_;
    bool call_covered_ = false;  ///< a page is over the cockpit with a call in it
    bool left_by_drive_ = false; ///< this step's leaving is the drive's: a call in it is hung up
    std::optional<assets::ringing> ringing_; ///< what rings now
    int ring_ticks_ = 0;
    int hit_ticks_ = 0, ram_ticks_ = 0; ///< how long the strip over a call still says a blow
    /// A tick of what is offered, and of what the strip over a call shows.
    void step_calls(screen_context& ctx);
    void say_script_notice();
    bool input_break_ = false;
    bool stepping_ = false; ///< see `stepping`
    bool lent_ = true;      ///< see `has_lent_ship`
    /// The call's tick, after the cockpit's, given what the cockpit asks for.
    screen_action step_call(screen_context& ctx, screen_action action);
    /// Opens the pause over the cockpit (none: there is no pause page).
    std::optional<screen_action> open_pause(screen_context& ctx);
    void draw_call(screen_context& ctx);
    std::shared_ptr<std::unique_ptr<screen>> loaded_ =
        std::make_shared<std::unique_ptr<screen>>(); ///< the screen the probe found to open
    std::shared_ptr<int>
        departure_; ///< set by the chart over the fight when the spindrive is asked for
    bool doors_colours_gone_ = false;
    int drive_left_ = 0; ///< game frames of the spindrive's rush still to run
    /// The spindrive's hum (see `hum_the_drive`): the voice that plays it (0: none), whether it has
    /// been asked for, whether the cockpit that follows the rush plays the fall, and whether the
    /// fall is to be played by this cockpit's first update.
    audio::voice_id drive_voice_ = 0;
    bool drive_hum_begun_ = false, drive_hands_on_ = false, drive_falls_ = false;
    int coming_in_ = 0;        ///< game frames of the way in still to run (see `come_out_of_drive`)
    bool fleet_shown_ = false; ///< see `show_the_fleet`
    /// How far off the ships still are with the view running in from the drive (0: where they are).
    int held_back() const {
        return coming_in_ > 0 && !fleet_shown_ ? coming_in_distance(coming_in_) : 0;
    }
    void take_stars(); ///< the stars of the screen before, if they are the ones to go on with
    /// Draws the layout's sky (in place of the stars' field) and dust over the view `left`, `top`,
    /// `w`, `h` as seen from `look` through a picture plane `focal` away; `dust` is the dust of the
    /// eye that looks.
    void draw_sky(const flight::attitude& look, flight::dust& dust, int left, int top, int w, int h,
                  int focal);
    /// The same as the world draws it.
    virtual void draw_sky_of_world(const flight::attitude& look, flight::dust& dust, int left,
                                   int top, int w, int h, int focal) = 0;
    /// Moves the dust by how far the eye has gone since the last frame; with `glide`, also by the
    /// distance the ship's speed covers along its heading (for the frames in which the ship's
    /// object stands still).
    virtual void move_dust(bool glide) = 0;
    /// Scatters the sky and the dust the layout asks for.
    void setup_sky();
    /// Puts the sky's and the dust's colours, where the layout gives them, in the palette.
    void apply_sky_colours(render::renderer& r) const;
    bool sky_on() const { return sky_.size() > 0; }
    flight::sky sky_;
    flight::dust dust_, missile_dust_; ///< the specks round the ship and round the craft flown
    std::array<std::uint8_t, layer_colours::most> sky_entries_{}, dust_entries_{};
    int sky_entry_count_ = 0, dust_entry_count_ = 0;
    int dust_eye_ = -1;            ///< whose movement the dust last followed
    std::array<int, 3> dust_at_{}; ///< where that eye was
    /// The renderer of the picture being drawn keeps the world's brushes for a GPU: the sky and
    /// the dust are told to it as strokes too (`cockpit_compositor::begin_world`).
    bool brushes_kept_ = false;
    int dust_launches_ = 0;              ///< how many times a craft's dust has been scattered
    void move_stars(bool glide = false); ///< the stars' step of one game frame, by what the flown
                                         ///< craft has turned and its speed
    int arrival_updates_ = 0;            ///< updates since the cockpit appeared out of the bay
    void draw_doors();
    int blaster_charge_ = 0;  ///< what the blasters of a craft have to fire with (0 to 0x800)
    int blaster_clock_ = 0;   ///< ticks until a craft's blasters may fire again
    bool fire_ready_ = false; ///< the fire key was let go since the view changed or a page closed
    /// Puts a page over the cockpit.
    ui::screen_action open_over(std::unique_ptr<ui::screen> page);
    /// How many shots each of the turret's four barrels has in it (0..3: one comes back every
    /// eighth beat of the game's clock).
    std::array<int, 4> turret_heat_{};
    /// The turret working by itself: frames until its next volley, which barrel is next, and
    /// whether the console has said that it fires.
    int gunner_clock_ = 0, gunner_gun_ = 0;
    bool gunner_told_ = false;
    int wingman_clock_ = 0;
    bool wingman_told_ = false;
    /// The mind has had the ship since the player last had the cockpit (so that the throttle is
    /// left as the player set it), and whether the console has said that it takes it.
    bool tug_taken_ = false;
    bool tug_told_ = false;
    /// A sound by name, or by a species' number.
    using sound_wanted = std::variant<cues::name, int>;
    /// Plays what is waiting in `cues_`, and empties it.
    void play_waiting(screen_context& ctx);
    /// Keeps the hum of the spindrive going while the rush lasts, if the game has one: starts it
    /// (the whole spin-up if the rush is at its start, the steady note if it is not: a game loaded
    /// in the rush, or the sound switched on in it) and again when the voice was lost.
    void hum_the_drive(screen_context& ctx);
    /// Fades the hum out where the rush ends or is left. True if the fall is to be played (when the
    /// cockpit that follows does not play it): the caller plays it after the sounds are stopped.
    bool end_drive_hum(screen_context& ctx);
    std::vector<sound_wanted>
        cues_; ///< sounds the last frame asked for, played at the end of the tick
    std::vector<drive_hit> drive_hits_;
    std::size_t drive_hit_ = 0;
    int drive_hit_left_ = 0; ///< ticks the hit on show has left
    std::function<std::unique_ptr<screen>()> after_hits_;
    bool back_from_room_ = false; ///< the engine room was opened over this cockpit
    bool covered_ = false;        ///< a page was opened over this cockpit since it last drew
    std::shared_ptr<combat_screen* const> self_ = std::make_shared<combat_screen* const>(this);
    int slider_speed() const; ///< the speed the slider shows
    bool surging_out() const; ///< the ship is still surging out of the bay
    /// What a slider of the true speed shows: none where the layout has no such slider or the
    /// fight does not tell the ship's whole motion.
    virtual std::optional<true_speed_reading> true_speed_now() const { return std::nullopt; }
    /// Where a slider's throttle tick is: none where the layout has no tick, or while the
    /// throttle is not the pilot's setting for the ship's engines (another station is flown, the
    /// drive, the way out of it or out of the bay, a passage).
    std::optional<throttle_reading> throttle_now() const;
    int missiles_ = 10;
    bool missiles_returned_ = false; ///< the unguided ones still flying at the end went back
    std::unique_ptr<controls::flight_controls> controls_; ///< reads the player's wishes
    /// What the controls need to know of what is flown.
    virtual controls::flight_situation situation() const = 0;
    /// Gives the view's painter what it draws the fight with (a world with a painter of its own).
    virtual void bind_view() {}
    void choose_next_target();
    std::string target_text() const;
    bool is_enemy_ship(const combat::sim_object& o) const;
    /// The catalogue of the file a model is in (null where the game has none).
    const formats::model_catalog* model_file(std::uint16_t model) const;
    void launch(int type);
    /// The spares of the ship's item `item`, or null where the ship has no such list (or no item).
    int* spares_of(int item);
    /// The craft the cockpit shows as carried: the spares of the launched items where the game
    /// counts them so, or the one store.
    int carried_craft() const;
    /// Puts a craft of kind `type` back aboard (the store, or the item's spares).
    void take_aboard(int type, int count);
    content::palette palette_colours_;
    ship_palette palette_;
    present::view3d scene_view_; ///< how the scene is looked at
    std::unique_ptr<present::model_painter> painter_;
    /// The meshes of the view, on a layer of the picture's pixels that is put over the cockpit's
    /// picture once it is shown (a presentation that draws meshes has it; the view's pixels are
    /// transparent where nothing is drawn). The painters add their passes to it; the renderer the
    /// layer is put in may keep it to be drawn with the frame, and give back another.
    render::mesh_layer mesh_layer_;
    bool mesh_layer_ready_ = false;
    /// What is drawn on the cockpit's picture after the models, kept apart to go over their layer
    /// of meshes where the world's screen asks for it (`cockpit_over_meshes`): the picture as it
    /// was before (`under_models_`), the same with every byte turned over, drawn on alike (a pixel
    /// the same on both was drawn after the models), and what was drawn, laid on after the layer.
    std::vector<std::uint8_t> under_models_, after_models_turned_;
    content::image after_models_;
    std::vector<std::uint8_t> after_models_drawn_;
    bool after_models_kept_ = false;
    /// Starts keeping what is drawn after the models apart (see above), where the world's screen
    /// asks for it (`cockpit_over_meshes`) and the models went on the layer.
    void keep_after_models(const present::paint_target& target);
    /// Whether what the cockpit draws on its own picture after the models (the beams, a ray, the
    /// glare, the bay's doors) goes over its layer of meshes, as the original games draw it (their
    /// screen: while their models are drawn by the GPU); else it is under the meshes, with the
    /// rest of that picture (the pack games' way).
    virtual bool cockpit_over_meshes() const { return false; }
    /// Takes what was drawn after the models off the picture (it is shown as it was under them).
    void split_after_models();
    /// Lays what was drawn after the models on `r`, over the layer of meshes.
    void lay_after_models(render::renderer& r);
    /// (A world with scenery bodies: the wide one.)
    virtual void place_scenery_bodies() {}
    present::view3d target_view_; ///< how the chosen target is looked at in the display
    std::unique_ptr<present::model_painter> target_painter_;
    cockpit_compositor compositor_; ///< puts the cockpit's picture together
    cockpit_view cockpit_full_;     ///< the picture in full colour under it
    cockpit_view missile_full_;     ///< and under the missile's panel
    std::vector<cockpit_view> craft_full_; ///< and under each craft's own (as `craft_art`)
    kept_pictures frames_kept_;            ///< the crafts' frames in full colour, as drawn
    clock_reading clock_now() const { return assets_.clock ? assets_.clock() : clock_reading{}; }
    std::vector<int> bar_values_; ///< what the panel's bars read this frame (kept to reuse)
    std::vector<int> bar_overs_;  ///< and what is laid over them
    /// The window the view looks out of (-1: from the layout's eye; a world with windows).
    virtual int window_shown() const { return -1; }
    /// Called as a frame of the fight is about to run, and after it.
    virtual void note_frame_begins() {}
    virtual void note_frame_ran() {}
    std::vector<int> indicator_values_; ///< what the panel's lamps read this frame
    std::vector<flight::turn_rates> pending_;
};

/// What a refused or made request on the trading table is told as.
const char* trade_status_message(trade::status st);

/// The trading table with one species: the player's items on the left, the species' on the right.
///
/// Keys: Up/Down move in a list, Left/Right switch lists, Enter puts one unit on the table (an
/// offer from the left list, a request from the right), A settles the deal, C clears the table, Tab
/// switches between components and resources, Escape leaves.
///
/// A pack's default page (`set_page_metrics`) is one page instead, of the interface's controls,
/// with the items of every family under headings, and the table holds items of any family. Over a
/// room (`opens_over`) it is a panel at the side with one list, in which Left and Right give and
/// take a good; with no room it is framed, with what the ship has, the table and what they have
/// side by side (or the one list, where the page is too small for three).
class trade_screen final : public screen {
public:
    std::string_view name() const override { return "trade"; }
    /// @param cargo  the player's cargo, updated when a deal is settled
    /// @param on_deal called after each settled deal
    trade_screen(const content::string_table& strings, std::string species,
                 const trade::price_row& prices, trade::ship_cargo& cargo,
                 std::function<void(const trade::deal&)> on_deal = nullptr,
                 const trade::rule_numbers& numbers = {});

    screen_action update(screen_context& ctx) override;
    void draw(screen_context& ctx) override;
    core::layout_space layout() const override;
    /// Makes it a pack's default page, in the space of `metrics` (a pack's frame and font). The two
    /// kinds of goods are one table: a deal may hold items of any family. (What follows, to
    /// `set_item_pictures`, is of that page alone, and set after this.)
    void set_page_metrics(const default_metrics& metrics);
    /// The colours it is in (the scheme of the game's other menus).
    void set_menu_scheme(ui::page_scheme scheme);
    void set_words(const supply::trade_page_words& words);
    /// Whether the fuel aboard is told (not in a game that has none).
    void set_tells_fuel(bool tells);
    /// Where the pack's own picture of an item comes from (null for one it has none of: a built-in
    /// one is drawn).
    void set_item_pictures(
        std::function<std::shared_ptr<const content::image>(const trade::item&)> find);
    void opens_over(ui::screen_backdrop under) override;
    /// The buttons a pack adds between the clear and the leaving (at most
    /// `most_default_extra_buttons`), and what they call. Only the default page has them.
    void set_extra_buttons(std::vector<trade_extra_button> buttons, trade_extra_ways ways) {
        extras_ = std::move(buttons);
        ways_ = std::move(ways);
    }

    /// One line of a list of the default page: the heading of a family (`item` -1, the words in
    /// `words`) or an item (`item` its number).
    using line = trade_line;
    /// The lines of the player's list (`right` false) or the species' list, in the order of the
    /// game's families, each family's heading before its items; a family with no items has none.
    std::vector<line> lines(bool right) const;
    /// The lines of the one list: every item of either.
    std::vector<line> all_lines() const;
    /// The words of the buttons, in order.
    std::vector<std::string> button_words() const;
    /// The default page's controls: an item is "goods/item:<n>" in the one list, "yours/yours:<n>"
    /// and "theirs/theirs:<n>" in the two, "give:<n>" and "take:<n>" on the table; the buttons are
    /// "deal", "clear", "extra:<n>" and "leave". Null for the page that is not one.
    const ui::control_set* controls() const;
    /// Whether the default page, as last laid out, has the one list, and whether it is over a room.
    bool one_list() const;
    bool over_a_screen() const;

    const trade::session& session() const { return session_; }
    /// What decides whether a deal is made, in place of the original's test.
    void set_deal_rule(trade::deal_rule rule) { session_.set_rule(std::move(rule)); }
    /// What the species will not trade, by what is on the table (the page of one table only).
    void set_refusals(trade::refusal_rule rule) { session_.set_refusals(std::move(rule)); }
    /// The words the game's rows refuse with: the default page keeps room for the longest, so that
    /// its buttons stay where they are whatever it says.
    void set_refusal_words(const std::vector<std::string>& words);
    /// The sentence the default page says now: what was last said, or else why no deal can be made
    /// while something refused is asked for, or how the deal stands.
    std::string said() const {
        bool bad = false;
        return page_ ? sentence(bad) : message_;
    }
    /// Lets the keys of the save and load dialog work on the page.
    void set_file_dialog(file_keys::opener open, std::string refusal = {}) {
        file_keys_.set(std::move(open), std::move(refusal));
    }

private:
    file_keys file_keys_;
    std::vector<int> left_items() const;
    std::vector<int> right_items() const;
    std::string item_name(int item) const;

    const content::string_table& strings_;
    std::string species_;
    trade::ship_cargo* cargo_;
    trade::session session_;
    std::function<void(const trade::deal&)> on_deal_;
    trade::category category_ = trade::category::components;
    bool on_right_ = false;
    std::size_t left_cursor_ = 0, right_cursor_ = 0;
    std::string message_;
    bool good_offer_ = false; ///< whether what is on the table would be accepted

    // The default page (default_trade_screen.cpp).
    struct pack_page;
    std::shared_ptr<pack_page> page_; ///< (none on another page)
    screen_action update_pack_page(screen_context& ctx);
    void draw_default(screen_context& ctx);
    /// Lays the page and its controls out as things stand.
    void lay_out(const render::renderer& r, const content::font& font);
    void place_parts(const render::renderer& r, const content::font& font);
    void add_one_list(ui::control_page& page);
    void add_three_parts(ui::control_page& page);
    ui::control_skin page_skin() const;
    /// The money and the fuel aboard, where the game has them.
    std::string table_foot() const;
    /// How wide the name of an item may be on its line laid in `a`.
    int name_room(const render::renderer& r, const content::font& font, const render::rect& a,
                  int item, bool theirs) const;
    void add_buttons(ui::control_page& page, const render::renderer& r, const content::font& font);
    void draw_good(const ui::control_paint& on, int item);
    void draw_shelf_line(const ui::control_paint& on, int item, bool theirs);
    void draw_tile(const ui::control_paint& on, int item, bool taken);
    void draw_item_picture(render::renderer& r, int item, const render::rect& area, bool dim);
    const content::font& page_font(const screen_context& ctx) const;
    /// The pack's own picture of an item, or the built-in one that comes nearest.
    const content::image* picture_of(int item);
    static void name_headings(std::vector<line>& lines);
    /// Says `words` until the next thing done: plainly (0), as good news (1) or as a refusal (2).
    void say(std::string words, int as);
    std::string sentence(bool& bad) const;
    /// How many lines, `most` at the most, the longest sentence the page can say takes in `room`
    /// units, where a name of a good has `names_room` on its line.
    int sentence_rows(const render::renderer& r, const content::font& font, int room,
                      int names_room, int most);
    /// How the deal stands, in a sentence.
    std::string state_words() const;
    /// Puts one of an item on the table: asked for (`requested`) or offered.
    void put_on_table(int item, bool requested);
    bool take_back(int item, bool requested);
    /// One less (-1: given back, or offered) or one more (1) of an item taken.
    void adjust(int item, int by);
    /// One more of an item the way it is going.
    void one_more(int item);
    /// What one side of the table holds (what is offered, or what is requested), of every family.
    std::vector<int> table_items(bool requested) const;
    /// Presses a button of the default page: the deal, the clear, the pack's own, the leaving.
    screen_action press_button(int button);
    bool page_pushed_ = false; ///< a page a button opened was over this one
    std::vector<trade_extra_button> extras_;
    trade_extra_ways ways_;
};

/// Runs a conversation: shows what is said and offers the choices that are available.
class dialog_screen final : public screen {
public:
    std::string_view name() const override { return "dialog"; }
    /// @param variables the values the conversation reads and changes (kept by the caller)
    dialog_screen(std::shared_ptr<const dialog::graph> graph,
                  std::map<std::string, std::int64_t>& variables,
                  const content::string_table& strings, std::string speaker);

    screen_action update(screen_context& ctx) override;
    void draw(screen_context& ctx) override;

    bool finished() const { return runner_.finished(); }

private:
    void rebuild_menu();
    std::shared_ptr<const dialog::graph> graph_;
    dialog::runner runner_;
    const content::string_table& strings_;
    std::string speaker_;
    ui::menu menu_;
    bool has_choices_ = false;
};

} // namespace starspeed::games::screens
