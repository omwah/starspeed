#pragma once

#include "content/content.h"
#include "games/common/audio/cue_names.h"
#include "games/common/combat/ship_model.h"
#include "games/common/combat/ship_shape.h"
#include "games/common/combat/ship_systems.h"
#include "games/common/screens/engine_room_layout.h"
#include "games/common/screens/file_keys.h"
#include "games/common/screens/page_draw.h"
#include "games/common/ui/screen.h"
#include "render/renderer.h"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::games::screens {

/// The ship's engine room as the original shows it: a circuit board with every fitted item laid out
/// on it, the items that work moving, the spare parts in the hold down the right-hand side. Where
/// everything is comes from its layout record.
class engine_room {
public:
    /// The layout record with what it names loaded: the pictures, the palette and the font.
    struct assets : engine_room_layout {
        std::shared_ptr<const content::image> backdrop, sheet_a, sheet_b;
        std::shared_ptr<const content::image> view; ///< in full colour, over the backdrop, or none
        std::shared_ptr<const content::image> fan_sheet; ///< none in a record without fans
        content::palette palette;
        /// Whether the display is in full colour, on which colours that are no entries are drawn as
        /// they are.
        bool in_full_colour = false;
        content::font font; ///< the words are set in this
    };
    static constexpr int spare_columns = engine_room_layout::spare_columns,
                         spare_rows = engine_room_layout::spare_rows;

    /// What is under the pointer: a place a fitting goes (the group, the slot and the column of
    /// spares it takes from), a column of spares, a keepsake (its place in the record's list is
    /// `column`; a click does nothing to it, and the drawing leaves it out while it is not held),
    /// an arrow of the rack, the button that fits the ship as new, or the hull's gauge.
    struct target {
        enum class kind {
            none,
            slot,
            spares,
            keepsake,
            rack_up,
            rack_down,
            refit,
            hull
        } what = kind::none;
        int group = 0, slot = 0, column = 0;
    };

    /// What moves from one frame to the next: where each list of frames has got to, the lights down the
    /// middle of the board, and which row of each spare column is shown.
    struct animation {
        std::vector<int> position; ///< the frame each list is at
        int lights = 0;
        std::vector<int> row = std::vector<int>(spare_columns); ///< for each column of spares
        std::array<int, engine_room_layout::flash_places>
            flash{}; ///< the places that can be lit up (0: plain)
        /// Which keepsakes of the record are held (set by the screen before each drawing; a
        /// keepsake past the end of the list is not).
        std::vector<bool> kept;
        /// How many of each are held, for the keepsakes that show a count (none: no count).
        std::vector<int> counts;
        /// With a rack: what stands in it, in order (columns of spares and keepsakes), as the
        /// ship and `kept` had it when last looked at, and how many places it is scrolled down.
        std::vector<target> racked;
        int scroll = 0;
        /// The column of the part chosen in the rack (-1: none).
        int chosen = -1;
        /// The socket a click emptied last and the part it gave back: the next click there tries
        /// the parts that the socket takes after that one first (-1: none).
        int emptied_group = -1, emptied_slot = -1, gave_back = -1;
        /// The column of what mends the hull, which a click on it in the rack chooses, with or
        /// without a rack to choose parts from, and which has to be chosen for a click on the
        /// gauge to mend (-1: the gauge needs nothing chosen).
        int mend_column = -1;
        /// Whether the record's button that fits the ship as new is there (set by the screen).
        bool refit = false;
        /// What the record's gauge of the hull shows, 0 to 100 (set by the screen before each
        /// drawing from what it is told; 100 while it is told nothing), and whether a click on
        /// it would mend the hull now.
        int hull = 100;
        bool hull_armed = false;
        /// The ticks of the game's clock the room has been open, which turn the record's fans
        /// (stepped by the screen; the drawing does not step it).
        int fan_ticks = 0;
        void advance(const assets& a);
    };

    /// What the room reads of a ship, whatever its shape: the kind fitted at a place of a group
    /// (0: none), whether it works and whether it was hit, the spares of a row of a column, and how
    /// many of the first columns of spares turn to their next row that has something in it.
    struct ship_view {
        virtual ~ship_view() = default;
        virtual int kind(int group, int slot) const = 0;
        virtual bool working(int group, int slot) const = 0;
        virtual bool hit(int group, int slot) const = 0;
        virtual int spare(int column, int row) const = 0;
        virtual int turning() const = 0;
        /// The column of spares the part fitted at a place belongs to (-1: none fitted, or the
        /// view does not say).
        virtual int part_column(int, int) const { return -1; }
        /// The kind (1 to 3) a hit knocked out of a place (0: none, or the view does not say).
        virtual int lost_kind(int, int) const { return 0; }
        /// The columns of the parts a place takes, in the order it takes them (none: the view
        /// does not say).
        virtual std::vector<int> taken_columns(int, int) const { return {}; }
    };

    explicit engine_room(assets a);
    const assets& data() const { return assets_; }
    const content::palette& palette() const { return assets_.palette; }
    animation start() const;

    /// Turns each column of spares whose row shown has nothing in it to its next row that has, and
    /// looks again at what stands in the rack (set `kept` first). A click takes the
    /// row shown, so the screen turns the columns when it is made and before and after each click.
    void turn_spares(const combat::ship_systems& ship, animation& a) const;
    /// Draws the room for the ship (and steps the frames and lights on, as the original does after each drawing),
    /// with the pointer where it is (the part of the board it is on is named below, a spare part it is on is
    /// listed).
    void draw(render::renderer& r, const combat::ship_systems& ship, animation& a, int pointer_x = -1,
              int pointer_y = -1) const;
    /// The same for a ship of the game's own shape: a group for each bay, a column of spares for
    /// each part the record shows. A socket's kind is 1 plus the place of the part fitted among
    /// those the socket takes (so a `kinds` place shows one picture for each of its first three).
    void turn_spares(const combat::declared_ship& ship, animation& a) const;
    void draw(render::renderer& r, const combat::declared_ship& ship, animation& a,
              int pointer_x = -1, int pointer_y = -1) const;

    /// What the record has at a point. What stands in a rack is not found by this: see below.
    target at(int x, int y) const;
    /// The same, with what stands in the rack as it is scrolled, and its arrows while it has more
    /// than its places show.
    target at(int x, int y, const animation& a) const;
    /// Whether the point is on the rack: from its first arrow to its last, and as wide.
    bool over_rack(int x, int y) const;
    /// Scrolls the rack by places (down: more than none), as far as it goes. Whether it moved.
    bool scroll_rack(animation& a, int by) const;
    /// A step of the keys up (`by` -1) or down (1) from a point in a place of the rack: the point
    /// goes to the middle of the next place, or, at the first or last place, the rack scrolls under
    /// it. Whether it did either (if not, the keys move the pointer as they do elsewhere).
    bool step_rack(animation& a, int x, int& y, int by) const;
    /// Where each fitting came from (the row of spares), so that taking it off puts it back.
    using sources = std::array<std::array<int, 13>, 5>;
    /// A click at a point: a place is filled from the spares (or emptied into them), or a column of spares is turned
    /// to its next row. Returns the sound to make (0: none).
    cues::name click(combat::ship_systems& ship, animation& a, sources& from, int x, int y) const;
    /// A click for a ship of the game's own shape: a socket that holds a part gives it back to the
    /// spares; an empty one takes the part chosen in the rack if the pick names no column and the
    /// socket takes it, else the first the hold has of the part of the pick's column and those the
    /// socket takes, in their order. In the socket that the last click emptied that order begins
    /// after the part it gave back, so that clicks go through all that fit there. A socket refuses
    /// (the refusal's sound) where its pick's column is of a part it does not take, or the hold
    /// has nothing for it. In a rack to
    /// choose from, a click on a part some socket takes chooses it, and a second click lets it go.
    /// What mends the hull (`animation::mend_column`) is chosen and let go the same way.
    /// A column of spares is turned as before (one row has nothing to turn).
    cues::name click(combat::declared_ship& ship, animation& a, int x, int y) const;
    /// The words broken into lines no wider than `width` (a word wider than that stands alone).
    std::vector<std::string> wrap(render::renderer& r, const std::string& words, int width) const;
    /// Which fitting is the one that is lit up (one of the board's places that can be), as group
    /// and slot.
    std::pair<int, int> flash_slot(int flash) const;

private:
    /// The pictures and the words a place has for the part of a column: its own, else those of the
    /// first place of the board that names the part (-1 and empty: none has).
    struct part_pictures {
        int list = -1, broken = -1, empty = -1;
        std::string empty_about;
    };
    part_pictures pictures_of(const engine_room_layout::place& at, int column) const;
    void turn_view(const ship_view& ship, animation& a) const;
    /// What stands in the rack now, and the scroll kept within it.
    void fill_rack(const ship_view& ship, animation& a) const;
    /// The place of the rack the point is in (-1: none).
    int rack_cell(int x, int y) const;
    /// How far the rack can be scrolled.
    int rack_most(const animation& a) const;
    /// The rack's places and arrows, the place the pointer is on outlined.
    void draw_rack(render::renderer& r, const ship_view& ship, const animation& a, int pointer_x,
                   int pointer_y) const;
    /// A keepsake's picture alone, in the middle of a box.
    void draw_kept_picture(render::renderer& r, const engine_room_layout::keepsake& s,
                           const engine_room_layout::box& at) const;
    /// Writes what the pointer is on as the record's tip: the name, then the part's words wrapped.
    void draw_tip(render::renderer& r, const ship_view& ship, const animation& a,
                  const target& here, int pointer_x, int pointer_y, int width) const;
    /// The button that fits the ship as new, `lit` while it is pointed at.
    void draw_refit(render::renderer& r, bool lit) const;
    /// The keepsakes that are held, each in its box.
    void draw_keepsakes(render::renderer& r, const animation& a) const;
    /// A count over the bottom right corner of a box, on a patch of `fill`.
    void draw_count(render::renderer& r, const engine_room_layout::box& at, int count, int colour,
                    int fill) const;
    /// The room's own picture of a keepsake, drawn in a square of `side` units at `x`, `y`.
    void draw_glyph(render::renderer& r, const std::string& glyph, int x, int y, int side,
                    int colour) const;
    void draw_view(render::renderer& r, const ship_view& ship, animation& a, int pointer_x,
                   int pointer_y) const;
    assets assets_;
    mutable kept_pictures kept_; ///< the view, at the size it is drawn
    std::vector<content::image> a_, b_;
    std::vector<std::vector<content::image>> fans_; ///< each fan's frames
    render::view whole_screen() const;
    /// The record's gauge of the hull, `pointed` at or not.
    void draw_hull(render::renderer& r, const animation& a, bool pointed) const;
    /// The record's fans, each at the frame the ticks have turned it to.
    void draw_fans(render::renderer& r, const animation& a) const;
    void sprite_a(render::renderer& r, int index, int x, int y) const;
    void sprite_b(render::renderer& r, int index, int x, int y) const;
};

/// The engine room as a screen, in its record's space: shown until back (or the pointer's second
/// button) is pressed.
class engine_room_screen final : public ui::screen {
public:
    std::string_view name() const override { return name_; }
    /// What the screen reports itself as (`engine_room` unless it is told otherwise).
    void set_name(std::string name) { name_ = std::move(name); }
    engine_room_screen(std::shared_ptr<const engine_room> room, combat::ship_systems& ship,
                       std::function<void()> on_leave = nullptr);
    /// The room of a ship of any shape (the original games' or a game's own).
    engine_room_screen(std::shared_ptr<const engine_room> room, combat::ship_model& ship,
                       std::function<void()> on_leave = nullptr);
    /// The space of the room's record.
    core::layout_space layout() const override { return room_->data().space; }
    ui::screen_action update(ui::screen_context& ctx) override;
    void draw(ui::screen_context& ctx) override;
    /// Tells the room how many of the items the ship holds that are no part of it it holds, asked
    /// of each keepsake of the record by its item id, before each drawing (without it none is
    /// shown).
    void set_keepsakes(std::function<int(const std::string&)> held) { held_ = std::move(held); }
    /// The room the screen shows.
    const engine_room& room() const { return *room_; }
    /// How many places the rack is scrolled down.
    int rack_scroll() const { return animation_.scroll; }
    /// Shows the record's button that fits the ship as new (a record without one shows none) and
    /// has a click on it do `refit`.
    void set_refit(std::function<void()> refit) {
        refit_ = std::move(refit);
        animation_.refit = refit_ && room_->data().refit.present;
    }
    /// Tells the room's gauge of the hull what to show and do (a record without one shows none):
    /// `value` gives how sound the hull is, 0 to 100, asked before each drawing; `mend` is what
    /// a click on the gauge does, returning the sound to make (none: the click does nothing);
    /// `armed` says whether a click would mend it now, for the gauge's frame to show. With
    /// `with_item` (the number of an item of the game, for a ship of the game's own shape) the
    /// player first chooses that item in the rack: only then does a click on the gauge mend, or
    /// its frame say that it would. Without this the gauge stands at 100 and takes no click.
    void set_hull(std::function<int()> value, std::function<cues::name()> mend = nullptr,
                  std::function<bool()> armed = nullptr, int with_item = -1);
    /// Lets the keys of the save and load dialog work in the room.
    void set_file_dialog(file_keys::opener open, std::string refusal = {}) {
        file_keys_.set(std::move(open), std::move(refusal));
    }

private:
    std::string name_ = "engine_room";
    file_keys file_keys_;
    std::shared_ptr<const engine_room> room_;
    combat::ship_systems* ship_ = nullptr;      ///< the original games' ship, or
    combat::declared_ship* declared_ = nullptr; ///< a ship of the game's own shape
    std::function<void()> on_leave_;
    std::function<void()> refit_;
    std::function<int(const std::string&)> held_;
    std::function<int()> hull_;
    std::function<cues::name()> mend_hull_;
    std::function<bool()> hull_armed_;
    int mend_item_ = -1; ///< what has to be chosen for the gauge to mend (-1: nothing)
    engine_room::animation animation_;
    engine_room::sources source_row_{}; ///< the row of spares each fitting came from
    int pointer_x_ = 0, pointer_y_ = 0;
    ui::screen_action leave();
    /// Asks how many of each keepsake the ship holds.
    void read_held();
    /// Turns the columns of spares and looks again at the rack.
    void turn();
    /// Whether the gauge may mend: what it mends with is chosen, or it needs nothing.
    bool mending_chosen() const {
        return mend_item_ < 0 ||
               (animation_.mend_column >= 0 && animation_.chosen == animation_.mend_column);
    }
};

} // namespace starspeed::games::screens
