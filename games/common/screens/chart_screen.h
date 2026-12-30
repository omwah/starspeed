#pragma once

#include "core/words.h"
#include "games/common/screens/chart_layout.h"
#include "games/common/screens/chart_overlay.h"
#include "games/common/screens/chart_view.h"
#include "games/common/screens/cockpit_panel.h"
#include "games/common/screens/file_keys.h"
#include "games/common/screens/page_draw.h"
#include "games/common/screens/screens.h"
#include "games/common/screens/star_map_dots.h"
#include "games/common/screens/star_map_view.h"
#include "games/common/supply/star_map_look.h"
#include "games/common/ui/colour_places.h"
#include "games/common/ui/scroll_bar.h"

#include <array>
#include <bitset>
#include <entt/entt.hpp>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::games::screens {

/// The star chart of a cluster, as the ship's own view of it: the systems as points of light
/// turning slowly in the view, a box round the system the ship left and another round the one
/// chosen, a line between them and how much fuel the journey takes; under the view the chosen
/// system's star and planets, and its name in the bar.
class starmap_screen final : public screen {
public:
    /// (A system's information is a page of its own, shown by the chart.)
    bool takes_pages() const override { return true; }
    bool takes_requests() const override { return true; }
    void ask_to_save() override { file_keys_.ask_to_save(name(), selected()); }
    std::string_view name() const override { return informing_ ? "system_page" : "chart"; }
    using open_system = std::function<std::unique_ptr<screen>(entt::entity)>;
    /// The chart laid out as `layout` says (the original games' chart unless told otherwise).
    starmap_screen(environment env, std::vector<entt::entity> systems, open_system open,
                   chart_layout layout = original_chart_layout());
    core::layout_space layout() const override { return layout_.space; }
    /// Where the chart puts what it shows.
    const chart_layout& places() const { return layout_; }

    /// What the chart shows of the ship, asked on every frame of the chart's loop.
    struct state {
        std::array<std::int16_t, 3> ship{}; ///< where the ship is (a system, or on the way)
        entt::entity here = entt::null;     ///< the system the journey began at (boxed)
        instrument_readings instruments{.fuel = 0,
                                        .missiles = 0,
                                        .compass = {},
                                        .clock = {},
                                        .true_speed = {},
                                        .throttle = {}}; ///< what the panels show
        std::function<bool(int species)> species_met;    ///< the species has been talked to
    };
    /// What is needed to show the chart as the ship does (without it the chart is a plain list).
    struct assets {
        cockpit_panel::assets cockpit;
        content::palette palette;
        std::shared_ptr<const flight::flight_math> math;
        content::font font; ///< the small font the lines are set in
        std::string fuel_required, fuel_onboard, unknown_system, gathering;
        /// What the information key shows.
        struct information {
            std::vector<content::image> pictures; ///< the big pictures (the star's, the planets')
            std::vector<int> planet_picture;      ///< the picture for each temperature class
            std::vector<std::string> words; ///< the labels and answers, in the program's order
            std::vector<std::string> names; ///< star kinds, temperatures, atmospheres, planet kinds
        } info;
    };
    void set_assets(assets a);
    /// What a chart drawn as a map needs (a chart whose layout has `map`, given no cockpit).
    struct map_assets {
        std::shared_ptr<const content::image> picture; ///< the map, on the game's palette
        std::shared_ptr<const flight::flight_math> math;
        std::string fuel_required, fuel_onboard; ///< what stands before the two fuel numbers
        std::string distance =
            "Distance: "; ///< what stands before the distance in the bar of a roaming pointer's map
        /// The picture of the tide, drawn where the layout's `map.tide` names one (null: lines).
        std::shared_ptr<const content::image> tide_picture;
        /// The picture of the dimmed stars, where the layout's `map.dim` names one.
        std::shared_ptr<const content::image> dim_picture;
        /// The pictures in full colour over `picture` and `dim_picture` (null: none).
        std::shared_ptr<const content::image> view, dim_view;
        /// The sheet of needle frames of the layout's `map.dial` (null: no needle is drawn).
        std::shared_ptr<const content::image> dial_sheet;
        /// How the star map in three dimensions looks (null: plain dots, as the layout says), and
        /// what its automatic colours, its pictures and its lines are found by.
        struct space_look {
            std::shared_ptr<const supply::star_map_look> look;
            /// The palette entry of a system's sun, by what the game's files call the system in
            /// small letters.
            std::map<std::string, int, std::less<>> sun_colours;
            /// The palette entry of each species' systems, by its number (0 or none: not given).
            std::vector<std::uint8_t> holder_colours;
            /// The game's picture of that name (null: there is none).
            std::function<std::shared_ptr<const content::image>(const std::string&)> picture_of;
            /// What the cluster's file calls the system of that number, in small letters (nothing:
            /// it has none).
            std::function<std::string(int)> file_key;
            /// Whether a journey between two systems is one leg.
            std::function<bool(entt::entity, entt::entity)> one_leg;
            /// The dots' pictures, kept from one opening of the chart to the next (null: the chart
            /// has its own).
            std::shared_ptr<star_map::dot_store> dots;
        } space;
    };
    /// Draws the chart as the layout's map (nothing changes unless the layout has a map and the
    /// picture and the angle arithmetic are there).
    void set_map(map_assets map);
    /// Whether the chart is drawn as a map.
    bool is_map() const { return !assets_ && map_.has_value(); }
    /// Whether that map is the star map in three dimensions (the layout's mode `space`).
    bool is_space() const { return is_map() && space_.has_value(); }
    /// Whether the star map in three dimensions turns by itself as it opens (the player's setting;
    /// said before `set_map`). The player may stop or start it, until the map is left.
    void set_turning(bool by_itself) { turns_by_itself_ = by_itself; }
    /// As `set_turning`, with where the setting is kept: a change of it while the map is open is
    /// taken at once, over what the player had stopped or started.
    void follow_turning(std::function<bool()> setting) {
        turns_by_itself_ = setting();
        turning_setting_ = std::move(setting);
    }
    /// How that map is seen now (none on any other chart).
    const star_map::motion* space_motion() const { return space_ ? &space_->motion : nullptr; }
    /// For a program that changes the cluster while it shows it: the map is measured again from
    /// where the systems are now, stands still and is seen from `eye`.
    void look_from(const star_map::camera& eye);
    /// Which place by its system each name of that map had as it was last drawn, in the order of
    /// the systems (0: where it belongs; -1: not drawn).
    std::vector<int> name_places() const {
        return space_ ? space_->names.number : std::vector<int>{};
    }
    /// Where the small sign is that stops and starts its turning, in the chart's units.
    render::rect turning_sign() const;
    /// Where a system is in the view now, from the view's top left (none without the angle
    /// arithmetic, or for a system that is not on the chart).
    std::optional<chart::point> shown_at(entt::entity system) const;
    void set_state(std::function<state()> source) { state_ = std::move(source); }
    /// What a game's rules put over the chart (marks by systems, the tide), asked each time the
    /// map is drawn; only a chart drawn as a map shows it.
    void set_overlay(std::function<chart_overlay()> source) { overlay_ = std::move(source); }
    /// What the journey to a system costs in fuel.
    /// Moves the eye by `by` along the view (Hyperspeed's third cluster is viewed from 400 nearer).
    void move_eye(int by) { camera_.zoom = static_cast<std::int16_t>(camera_.zoom + by); }
    void set_fuel_cost(std::function<int(entt::entity)> cost) { fuel_cost_ = std::move(cost); }
    /// The words that stand before the numbers the plain list tells of the chosen journey (where
    /// its layout places them).
    struct journey_words {
        std::string fuel_required = core::tr("journey.fuel_required"),
                    fuel_onboard = core::tr("journey.fuel_onboard"),
                    distance = core::tr("journey.distance");
    };
    void set_journey_words(journey_words words) { journey_words_ = std::move(words); }
    /// A line of warning for the journey to a system that is let go (empty: none): the bar says it
    /// while the system is chosen, in place of its name.
    void set_journey_note(std::function<std::string(entt::entity)> note) {
        journey_note_ = std::move(note);
    }
    /// What the bar says: a refusal or report if there is one, else the journey's warning, else the
    /// chosen system's name (and, on a map with a roaming pointer, how far it is).
    std::string bar_line() const;

    screen_action update(screen_context& ctx) override;
    void draw(screen_context& ctx) override;
    /// The pointer steers the view, except on a map with a roaming pointer: there it is free.
    bool captures_mouse() const override { return !roams(); }
    /// Whether the chart is a map whose pointer roams the whole of it.
    bool roams() const {
        return is_map() && layout_.map && (space_ || layout_.map->pointer.has_value());
    }
    /// The system the roaming pointer is over (its index among the chart's systems), if any is in
    /// reach.
    std::optional<std::size_t> hovered() const { return hover_; }
    /// What the bar of a map with a roaming pointer says of the chosen system: its name and how far
    /// it is from the ship (empty when the chart has no systems).
    std::string chosen_line() const;

    /// Travel to the selected system: it returns the screen the journey leads to (an encounter, the
    /// system on arrival), or null with a `refusal` (shown in the bar) when the ship cannot go, or
    /// null with none when there is nowhere to go (the system opens).
    using travel_fn = std::function<std::unique_ptr<screen>(entt::entity, std::string& refusal)>;
    void set_travel(travel_fn travel) { travel_ = std::move(travel); }

    /// The emergency spindrive (the drive key with Alt held), asked for in the same way.
    void set_emergency(travel_fn travel) { emergency_ = std::move(travel); }
    /// The mine key on a planet's information: what it says (a refusal, or the mining done).
    using mine_fn = std::function<std::string(entt::entity system, int body)>;
    void set_mine(mine_fn mine) { mine_ = std::move(mine); }
    /// Called with the system whenever the player moves the cursor to another.
    void set_remember(std::function<void(entt::entity)> remember) {
        remember_ = std::move(remember);
    }
    /// Opens on the information page of `system` (the way the probe shows what it found).
    void show_information(entt::entity system);
    /// Asked on each tick: when it says yes the chart closes (it was over a fight that is leaving).
    void set_close_when(std::function<bool()> when) { close_when_ = std::move(when); }
    /// Where leaving the chart goes: the screen `leave` makes takes the chart's place; when it
    /// makes none (or this is not set) the chart is popped, as the original games' is.
    void set_leave(std::function<std::unique_ptr<screen>()> leave) { leave_ = std::move(leave); }
    /// Lets the keys of the save and load dialog work on the chart and on a system's page of it.
    void set_file_dialog(file_keys::opener open, std::string refusal = {}) {
        file_keys_.set(std::move(open), std::move(refusal));
    }
    /// Whether the keys of the save and load dialog work on it.
    bool has_file_dialog() const { return file_keys_.active(); }
    /// The line the chart shows in its bar (a refusal, a mining report), empty when none.
    const std::string& status() const { return status_; }

    entt::entity selected() const { return systems_.empty() ? entt::null : systems_[selected_]; }
    /// Puts the cursor on `system` (for picking with a pointer). @return false if it is not on this
    /// chart.
    bool select(entt::entity system);

    /// The turn of the view and its zoom (what the keys change, and the slow spin).
    const chart::camera& camera() const { return camera_; }
    /// The information on the chosen system is up, and what it is about (0 the star, 1.. a planet).
    bool informing() const { return informing_; }
    int body() const { return body_; }
    /// How many times the chart's loop has run.
    int loops() const { return loops_; }

    /// The deposit under a body of the information page: planet 1 has the system's first (the star,
    /// body 0, has none: 0xFF). The page names it and the mine key takes it.
    static int deposit_of(std::span<const std::uint8_t> slots, int body) {
        return body >= 1 && static_cast<std::size_t>(body) <= slots.size()
                   ? slots[static_cast<std::size_t>(body - 1)]
                   : 0xFF;
    }
    /// The body the information page's choice moves to from `body` (0 the star, 1 to 10 its
    /// planets): the next one there is in the system's row, `direction` forward or back.
    static int body_after(std::span<const std::uint8_t> row, int body, int direction);
    /// The words the information page uses for what lies at a planet (an index into its words), and
    /// whether it adds that it has been mined; `deposit` is the planet's byte.
    static std::pair<int, bool> deposit_words(int deposit);
    /// Which way a movement of the pointer steps through a system's bodies on the information page:
    /// -1, 0 or 1 (it must move further than the layout's `body_motion`).
    int body_step_for_motion(int dx) const {
        return dx < -layout_.body_motion ? -1 : dx > layout_.body_motion ? 1 : 0;
    }

    /// The bar beside the plain chart's list, whose lines are `line_height` high (there is one only
    /// where the list is longer than the page).
    ui::scroll_bar plain_bar(int line_height);

private:
    void begin();
    void loop();
    void order_systems();
    void choose(std::size_t position);
    std::string name_of_selected() const;
    /// The view's marks and lines, and the systems as points if `points`.
    void draw_view(screen_context& ctx, const flight::flight_math& math, bool points);
    void draw_map(screen_context& ctx);
    /// Puts the layout's colours, and those of the marks in `overlay`, in entries of the palette as
    /// it stands that nothing else is drawn in: not `used`, nor `left`, which change as the chart
    /// is shown. (All are entries already: nothing is done.)
    void place_colours(const screen_context& ctx, std::bitset<256> used,
                       const std::bitset<256>& left, chart_overlay* overlay);
    bool own_colours(const chart_overlay* overlay) const;
    /// The entries the chart in the cockpit draws in besides the panel's and its layout's, and
    /// those that change.
    std::pair<std::bitset<256>, std::bitset<256>>
    cockpit_entries(const content::image& panel_picture);
    /// The star map in three dimensions (chart_space.cpp): a tick of it, and its drawing over the
    /// page's picture.
    screen_action update_space(screen_context& ctx);
    /// The pointer on it: chooses, pushes the map, and says whether it asks to go.
    bool point_in_space(const input::input_state& in);
    /// The systems with their places, colours and names, as they are drawn and pointed at.
    std::vector<star_map::system> space_systems(const screen_context* ctx,
                                                const chart_overlay& overlay) const;
    /// Draws it; `over_cluster` draws what goes over its systems and under their names.
    void draw_space(screen_context& ctx, const chart_overlay& overlay,
                    const std::function<void()>& over_cluster);
    star_map::window space_window() const;
    /// Makes the map ready: its places, its lines, and how it begins.
    void open_space();
    /// A place of the cluster as the map has it (a look may draw the heights larger or smaller).
    star_map::vec3 space_place(int x, int y, int z) const;
    /// How the look file has a system drawn, made anew when it changes hands or its name.
    struct space_dot {
        std::string key;
        int holder = -1;
        render::ink colour = 15;
        double radius = 0;
        std::shared_ptr<star_map::dot_store::dot> picture; ///< none: a plain dot
    };
    const space_dot& dot_of(std::size_t system) const;
    space_dot make_dot(const star_system_info& s) const;
    /// Chooses the system of that index.
    void choose_system(std::size_t index);
    /// The chart is left: closed, or what its `leave` makes takes its place.
    screen_action leave_chart();
    /// The tide, `percent` of the view's height from its lower edge, where the layout has one.
    void draw_dim(screen_context& ctx, const flight::flight_math& math,
                  const chart_overlay& overlay);
    void draw_tide(screen_context& ctx, int percent);
    /// How many units of the view it covers (0 where the layout has none).
    int tide_height(int percent) const;
    /// The needle frame of the layout's `map.dial` for the `day` of the run, over the picture.
    void draw_dial(screen_context& ctx, int day);
    /// The marks of the overlay: a ring round the system's place and words under its name.
    void draw_marks(screen_context& ctx, const chart_overlay& overlay);
    /// Where the point (x, y, z) of the cluster is in the view, from the view's top left.
    chart::point place_in_view(const flight::flight_math& math, int x, int y, int z) const;
    void draw_below(screen_context& ctx);
    void draw_plain(screen_context& ctx);
    void draw_journey_lines(screen_context& ctx);
    /// How the plain list is laid out: the step between lines, how many the page holds, and the
    /// position of the line at its top (the list scrolls to keep the chosen system in view). The
    /// drawing and the pointer both read it, so they cannot disagree.
    struct plain_rows {
        int step = 1;
        std::size_t rows = 1;
        std::size_t first = 0;
    };
    plain_rows plain_rows_for(int line_height);
    std::size_t list_first_ =
        0; ///< the position of the list's top line, moved only to keep the chosen in view
    /// The position of the list's line at (x, y) of the page, if one is there.
    std::optional<std::size_t> plain_line_at(int x, int y, int line_height);
    void draw_information(screen_context& ctx);
    bool visited_selected() const;
    void move_body(int direction);
    /// The chart's view turned by a movement of the pointer.
    void turn_view(int dx, int dy);
    /// The next system out from the ship is chosen, or the one before; round at either end.
    void step_system(int direction);
    state current_state() const;
    int cost_of_selected() const;
    /// The roaming pointer: marks the system nearest it and, as the pointer moves, chooses it (no
    /// click is needed); a click on the chosen system goes.
    /// @return true when the pointer's click asks to go.
    bool roam(const input::input_state& in);
    void draw_pointer(screen_context& ctx);
    /// The drive's answer for the chosen system: the journey it leads to, or the page it opens.
    std::optional<screen_action> drive(bool emergency);

    environment env_;
    chart_layout layout_; ///< (its colours: the entries they were last drawn in)
    ui::given_colours given_;
    ui::kept_places places_;
    std::bitset<256> map_entries_; ///< those the map's pictures are drawn in
    /// Those the pictures of the chart in the cockpit are drawn in, once they are looked for.
    std::optional<std::bitset<256>> cockpit_pictures_;
    std::vector<entt::entity> systems_;
    open_system open_;
    travel_fn travel_, emergency_;
    mine_fn mine_;
    std::function<bool()> close_when_;
    std::function<std::unique_ptr<screen>()> leave_;
    file_keys file_keys_;
    std::function<state()> state_;
    std::function<chart_overlay()> overlay_;
    std::function<int(entt::entity)> fuel_cost_;
    journey_words journey_words_;
    std::function<std::string(entt::entity)> journey_note_;
    std::optional<assets> assets_;
    std::optional<map_assets> map_;
    kept_pictures kept_; ///< the map's pictures in full colour, at the size they are drawn
    /// What the star map in three dimensions keeps: how it is seen, and what the pointer holds.
    struct space_state {
        star_map::motion motion;
        /// A press of the pointer's left button that has not been let go: where it began, how far
        /// it has gone from there at the most, and what was under it.
        struct press {
            int x = 0, y = 0;
            bool dragged = false;
            bool on_sign = false;
            bool goes = false; ///< it is on the system that was chosen already
            std::optional<std::size_t> system;
        };
        std::optional<press> held;
        /// The lines between systems, and how each system is drawn (filled as they are asked for).
        struct line {
            std::size_t from = 0, to = 0;
            render::ink colour = 15;
            double width = 1;
            bool dashed = false;
        };
        std::vector<line> lines;
        mutable std::vector<space_dot> dots;
        std::optional<star_map::dust> lights;
        star_map::name_places names; ///< where each system's name was drawn last
    };
    std::optional<space_state> space_;
    bool turns_by_itself_ = true;
    std::function<bool()> turning_setting_;
    std::unique_ptr<cockpit_panel> panel_;
    content::palette colours_;
    std::function<void(entt::entity)> remember_;
    std::size_t selected_ = 0;       ///< the chosen system (its index)
    std::vector<std::size_t> order_; ///< the systems nearest the ship first
    std::size_t position_ = 0;       ///< where the chosen one is in `order_`
    chart::camera camera_;
    int clock_ = 0, loops_ = 0;
    int wait_ = 0; ///< ticks left of the wait for a system's data
    bool informing_ = false;
    int body_ = 0;
    int blink_ = 0;      ///< ticks until the chosen body blinks again
    bool flash_ = false; ///< this time round the loop the chosen body is hidden
    std::string status_;
    int status_ticks_ = 0;
    std::optional<std::size_t> hover_;  ///< the system the roaming pointer is over
    int pointer_x_ = 0, pointer_y_ = 0; ///< where the roaming pointer is, in the chart's units
    bool pointer_seen_ = false;         ///< whether the roaming pointer has been seen yet
    int motion_x_ = 0,
        motion_y_ = 0; ///< how far the pointer has moved since the last time round the loop
    // What the keys asked for since the last time round the loop.
    struct wants {
        bool left = false, right = false, up = false, down = false, zoom_in = false,
             zoom_out = false;
        bool next = false, previous = false, home = false, drive = false;
    } wants_;
};

} // namespace starspeed::games::screens
