#pragma once
/// The shape of the player's ship that the program used to fix: how many bays it has, how many
/// sockets each bay has and which parts each socket takes, what a new ship is fitted with, the
/// spares it carries and its plating. A game gives it in `rules/ship.json`; a game that gives none
/// has the original games' ship, whose routines (`ship_systems`) are served through the same
/// interface as any other.
///
/// There are three things here. `ship_shape` is what the file says, by the ids of the game's items.
/// `ship_layout` is the shape with the ids resolved against the game's list of items.
/// `declared_ship` is a ship of that layout: what is fitted in each socket, what works, what was
/// hit, the spares and the plating. The routines of `standard_ship` work on a `declared_ship` with
/// arithmetic that needs no knowledge of the game's parts; a game that wants other arithmetic gives
/// its own rules.
#include "core/error.h"
#include "core/rng.h"
#include "games/common/combat/fight_traits.h"
#include "games/common/trade/item_table.h"

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::games::combat {

/// What `rules/ship.json` says, with the parts named by the ids of the game's items.
struct ship_shape {
    /// What bounds a file's counts (it is untrusted input).
    static constexpr int most_bays = 16;
    static constexpr int most_sockets_in_bay = 64;
    static constexpr int most_sockets = 256;
    static constexpr int most_takes = 16;
    static constexpr int most_hit_table = 64;
    static constexpr int most_count = 32767;
    static constexpr int most_gauges = 16;
    static constexpr int most_lights = 256;
    static constexpr int most_heavy = 16;
    static constexpr int most_refit_spares = 64;
    static constexpr int most_numbers = 32;

    /// A place in a bay that holds one part, of the kinds it takes.
    struct socket {
        std::vector<std::string> takes; ///< ids of the items the socket takes
        friend bool operator==(const socket&, const socket&) = default;
    };
    struct bay {
        std::string name; ///< a plain name, unique among the bays
        std::vector<socket> sockets;
        friend bool operator==(const bay&, const bay&) = default;
    };

    /// A socket named by its bay's number and its place in the bay.
    struct place {
        int bay = -1;
        int socket = 0;
        friend bool operator==(const place&, const place&) = default;
    };
    /// What the program asks of the ship that depends on which place does what. A game that gives
    /// none of these has the defaults written beside each.
    struct roles {
        /// The socket whose working part the emergency spindrive needs (none: no part is needed).
        std::optional<place> navigator;
        /// The bay each bar of the cockpit's gauges shows the working share of, one for each bar
        /// of the cockpit's table (-1: the bar is never dark). Default: bar `i` shows bay `i`.
        std::vector<int> gauges;
        /// The socket each light on the cockpit's panels shows, in the panels' order. Default: the
        /// sockets in order, bay by bay.
        std::vector<place> lights;
        /// The turret's barrels: four sockets of `bay`, the first four or those `sockets` names (a
        /// barrel fires while its socket works), `volley` of them at a time (1 one after another, 2
        /// two at a time, 3 all; the ship has no switch for it), a barrel `cooled` never runs hot,
        /// and one that holds a part of `heavy` fires the heavier bolt (where the game's fight
        /// rules allow it).
        struct turret_roles {
            int bay = -1;
            int volley = 1;
            bool cooled = false;
            std::vector<std::string> heavy;
            /// The socket of `bay` each barrel is, in the barrels' order; empty: the first four.
            std::vector<int> sockets;
            /// The part that works the turret by itself while it is fitted anywhere and works;
            /// empty: none does.
            std::string mind;
            friend bool operator==(const turret_roles&, const turret_roles&) = default;
        };
        std::optional<turret_roles> turret; ///< default: the ship has no turret
        /// The part that flies a launched fighter craft by itself while it is fitted anywhere and
        /// works; empty: none does.
        std::string fighter_mind;
        /// With `part` fitted at `at` a species that is jammed by it cannot bring its weapons to
        /// bear.
        struct jam {
            place at;
            std::string part;
            friend bool operator==(const jam&, const jam&) = default;
        };
        std::optional<jam> weapon_jam; ///< default: no part jams a species' weapons
        /// What a conversation counts as carried and not fitted: the parts of `bays` that are
        /// fitted and do not work, and the spares of `spares`, are what a refit clears; the same
        /// of every other bay and item is what it keeps. Default: nothing is cleared.
        struct refit_roles {
            std::vector<int> bays;
            std::vector<std::string> spares;
            friend bool operator==(const refit_roles&, const refit_roles&) = default;
        };
        refit_roles refit;
        friend bool operator==(const roles&, const roles&) = default;
    };

    /// What a practice engine room of a game stocks besides the parts (a game that gives none has
    /// no such room): how many of each launched craft the ship carries as an item, and counts of
    /// other fitted-kind items by id; and the parts it does not stock.
    struct practice_stock {
        int craft = 0;
        std::map<std::string, int> stores;
        std::vector<std::string> without; ///< ids of parts a socket takes that are not stocked
        friend bool operator==(const practice_stock&, const practice_stock&) = default;
    };

    /// What each working part of one item above a count adds: `percent` for each. The default (an
    /// empty `part`) adds nothing.
    struct surplus {
        std::string part;
        int above = 0;   ///< the working parts of the item that add nothing
        int percent = 0; ///< what each one above that adds
        friend bool operator==(const surplus&, const surplus&) = default;
    };
    /// The most of a `surplus`'s percent.
    static constexpr int most_surplus_percent = 100;
    /// What parts above a count add in a fight, over the ship's arithmetic: the main gun's rate of
    /// fire, the top speed with the main drive's acceleration, the turn rate, and the share of
    /// hits from ahead and from astern that are turned aside.
    struct surplus_roles {
        surplus gun_rate, drive, turn, shield_front, shield_back;
        friend bool operator==(const surplus_roles&, const surplus_roles&) = default;
    };

    std::vector<bay> bays;
    roles role;
    surplus_roles above;                    ///< default: no part adds anything above any count
    std::optional<practice_stock> practice; ///< default: no practice engine room
    /// A ship's hull: how sound it is, from `full_hull` percent down to 0, kept between fights and
    /// in saves. What a hit does not spend on breaking a part wears it, and no hit takes the
    /// plating or a spare (`standard_ship::hit_with_hull`). A ship destroyed has none left.
    struct hull_rules {
        int points_per_percent = 1; ///< the points of a hit that wear one percent
        int low = 30;               ///< at this percent or under a fight warns of it
        std::string plating;        ///< the id of the item a piece of which mends it
        int plating_percent = 1;    ///< the percent a piece mends
        friend bool operator==(const hull_rules&, const hull_rules&) = default;
    };
    static constexpr int full_hull = 100;
    /// What `hit_table` holds for the bare hull, which has no part to break.
    static constexpr int bare_hull = -1;

    /// What a new ship is fitted with: for each bay, the id fitted in each socket in turn (empty:
    /// none). A bay's list may be shorter than its sockets: the rest are empty.
    std::vector<std::vector<std::string>> fitted;
    std::map<std::string, int> spares; ///< what a new ship carries as spares, by the item's id
    int plating = 0;                   ///< what a new ship carries as plating
    /// Which bay each value of a draw picks for a hit (or `bare_hull`, for a ship with a hull);
    /// empty: every bay is as likely as another.
    std::vector<int> hit_table;
    std::optional<hull_rules> hull; ///< default: the ship has no hull
    /// Whether a saved ship made for another arrangement of what the sockets take is refitted as
    /// it is read (see `read_ship`), instead of being refused.
    bool refit_saved = false;
    /// Numbers by name for a game's own rules of its ship (the program's rules read none).
    std::map<std::string, int> numbers;
    bool declared = false; ///< whether the game gave a file at all

    /// Whether the game gave its ship (a game with its own rules must).
    bool complete() const { return declared; }
    friend bool operator==(const ship_shape&, const ship_shape&) = default;
};

/// A ship shape with its ids resolved against a game's list of items.
struct ship_layout {
    struct socket {
        std::vector<int> takes; ///< the numbers of the items the socket takes
    };
    struct bay {
        std::string name;
        std::vector<socket> sockets;
    };
    std::vector<bay> bays;
    std::vector<std::string> item_ids; ///< every item's id, by number (for what is saved)
    std::vector<int> parts;            ///< the numbers of the items a ship fits
    std::vector<std::vector<int>>
        new_fitted;              ///< for each socket the item fitted in a new ship (-1: none)
    std::vector<int> new_spares; ///< a new ship's spares by item number
    int plating = 0;
    std::vector<int> hit_table;
    /// The shape's `hull`, with the plating resolved to the number of the game's item.
    struct hull_rules {
        int points_per_percent = 1;
        int low = 30;
        int plating = -1;
        int plating_percent = 1;
    };
    std::optional<hull_rules> hull;
    /// The roles, with the ids resolved to the numbers of the game's items.
    ship_shape::roles role;
    std::vector<int> heavy_parts, refit_spares;
    int jam_part = -1;
    int turret_mind = -1; ///< the item of the turret's `mind` (-1: none)
    int fighter_mind = -1; ///< the item of the fighter's `mind` (-1: none)
    /// The practice stock with its stores resolved to the numbers of the game's items.
    struct practice_stock {
        int craft = 0;
        std::vector<std::pair<int, int>> stores; ///< item number, count
        std::vector<int> without;                ///< numbers of the parts not stocked
    };
    std::optional<practice_stock> practice;
    /// The shape's `above`, with each part resolved to the number of the game's item (-1: none).
    struct surplus {
        int part = -1;
        int above = 0;
        int percent = 0;
    };
    struct surplus_roles {
        surplus gun_rate, drive, turn, shield_front, shield_back;
    } above;
    bool refit_saved = false;           ///< the shape's `refit_saved`
    std::map<std::string, int> numbers; ///< the shape's `numbers`
    /// The shape's number of this name, or `otherwise` when it gives none.
    int number(const std::string& name, int otherwise) const {
        const auto at = numbers.find(name);
        return at == numbers.end() ? otherwise : at->second;
    }

    /// The layout the shape gives, or why it does not fit the list: an id that is no item, a socket
    /// that takes an item the ship does not fit (an item of a kind that is not `fitted`), a part
    /// fitted where the socket does not take it, spares of an item that is not fitted, a table that
    /// names a bay the ship does not have.
    static core::result<ship_layout> make(const ship_shape& shape, const trade::item_table& items);

    int socket_count(int bay) const {
        return static_cast<int>(bays[static_cast<std::size_t>(bay)].sockets.size());
    }
    int total_sockets() const;
};

/// A ship of a layout: what is fitted where, and the stores.
struct declared_ship {
    struct socket_state {
        int part = -1;        ///< the number of the item fitted (-1: none)
        bool working = false; ///< whether it works (a copy of `part >= 0` for the standard rules)
        bool hit = false;     ///< whether it was knocked out by a hit (an upset turns it back)
        /// The number of the item a hit knocked out of it; it is read only while `hit` is set
        /// (-1: not known, as in a ship saved before this was kept).
        int lost = -1;
    };
    std::shared_ptr<const ship_layout> layout;
    std::vector<std::vector<socket_state>> bays;
    std::vector<int> spares; ///< by item number
    int plating = 0;
    /// How sound the hull is, in percent: `ship_shape::full_hull` for a new ship, 0 for one that is
    /// destroyed. Only a layout with a `hull` ever changes it.
    int hull = ship_shape::full_hull;
    /// What took the last hit: a bay's number, or the number of bays for the plating and spares
    /// (and, for a ship with a hull, for the hull itself).
    int last_hit = 0;

    /// A new ship of the layout: what the layout fits, its spares and plating.
    static declared_ship fresh(std::shared_ptr<const ship_layout> layout);
    /// Works out what is working from what is fitted.
    void refresh();
    int bay_count() const { return static_cast<int>(bays.size()); }
    /// How many sockets of a bay hold a working part, and how many of all bays hold a part.
    int working_in(int bay) const;
    int fitted_count() const;
    /// How many of the spares and plating there are in all.
    int reserves() const;
    /// How many sockets hold a working part of the bonus's item above the count that adds nothing
    /// (0 for a bonus that names no part).
    int working_above(const ship_layout::surplus& bonus) const;
};

/// The delay between shots with `extra` parts each adding `percent` to the rate of fire: `delay`
/// times 100 over (100 + extra * percent), to the nearest whole tick, but at least a tick less for
/// each of them (so that no part is lost to rounding) and never under one.
int quicker_delay(int delay, int extra, int percent);

/// Adds to the spares what a practice engine room holds: of every part some socket takes (but
/// those the stock leaves out), as many as there are sockets that take it (so that any of them can
/// fill every place it goes in); of each item of `craft` at least the layout's count of craft; and
/// of each of the layout's practice stores at least its count. Does nothing for a layout with no
/// practice stock.
void stock_for_practice(declared_ship& ship, const std::vector<int>& craft);

/// Takes every spare of a part some socket takes out of the ship: what is left is what is carried
/// besides (craft, plating and other things).
void leave_spare_parts_behind(declared_ship& ship);

/// The ship's spares by item number, with nothing for an item no socket takes.
std::vector<int> spare_parts_of(const declared_ship& ship);

/// Puts `parts` (as `spare_parts_of` gives them) in the ship's spares of every item some socket
/// takes; the spares of other items are left as they are.
void lend_spare_parts(declared_ship& ship, const std::vector<int>& parts);

/// Keeps in `kept` a refit made on a copy of it: every socket that `after` has with another part
/// than `before` (or none where there was one) becomes in `kept` what `after` has; a socket left
/// as it was stays as `kept` had it, whatever had become of it in the copy. The spare parts of
/// `kept` are then what it does not fit of what it owned before, so that nothing is made or lost.
/// All three are ships of one layout.
void keep_refit(declared_ship& kept, const declared_ship& before, const declared_ship& after);

/// Fits `ship` as a new ship of its layout is fitted, with its own parts: what is in its sockets
/// goes to its spares first, and each socket a new ship fills is then given that part from them
/// (left empty when there is none). Nothing is made, and the plating and the other spares are not
/// touched.
void refit_as_new(declared_ship& ship);

/// What a ship of a declared layout does when its game gives no rules of its own: simple arithmetic
/// that reads only how many sockets hold a working part.
namespace standard_ship {
/// The bay a hit is dealt to (`ship_shape::bare_hull` where the table says the bare hull).
int pick_bay(const declared_ship& ship, core::rng& rng);
/// A hit: `amount` points knock out that many parts, one each, from a bay picked as above, then
/// plating, then the spares. Returns what found nothing to break. An `upsets` hit turns `amount`
/// parts of the bay over instead and returns `amount`. A ship with a hull is dealt it by
/// `hit_with_hull`, a point to a part.
int hit(declared_ship& ship, hit_effect effect, int amount, core::rng& rng);
/// A hit of `points` on a ship whose layout has a hull (else nothing happens and `points` is
/// returned), worth one part for each `points_per_part` of them. What the table draws takes it: a
/// bay loses that many working parts, each drawn among those left; an `upsets` hit draws as many
/// of the bay's working parts and of those a hit knocked out, and turns each over. Every point
/// that found no part (on the bare hull, in a bay with nothing left, or short of a whole part)
/// wears the hull, a percent for each `points_per_percent`, to the nearest. The plating and the
/// spares are never touched. A hit that is under a part and wears nothing draws no number.
/// Returns the points that broke nothing (all of them for an `upsets` hit).
int hit_with_hull(declared_ship& ship, hit_effect effect, int points, int points_per_part,
                  core::rng& rng);
/// Whether a piece of plating would mend the hull: the layout has one, the hull is worn and not
/// gone, and the ship holds a piece.
bool can_mend_hull(const declared_ship& ship);
/// Spends a piece of plating on the hull, if `can_mend_hull`; returns whether it did.
bool mend_hull(declared_ship& ship);
/// Gives up `count` parts on demand (not marked as hit): plating and spares first, then parts of a
/// bay picked evenly. Returns how many could not be found.
int demand(declared_ship& ship, int count, core::rng& rng);
/// The ship picked clean: all the reserves go, then every bay is emptied.
void strip(declared_ship& ship, core::rng& rng);
/// A talk's price: the first four parts of the third bay (the first if there are fewer) are taken
/// out and marked as hit.
void surrender(declared_ship& ship);
/// Every socket of a bay fitted again with the first part it takes, none marked as hit.
void restore(declared_ship& ship, int bay);
/// The capabilities: gun delay is 780 less 120 for each working part of the last bay (five at
/// most), gun damage 150 and 50 for each working part of the fourth bay (or the last, if fewer),
/// power 5 for each working part of all bays, a shield 1 for each working part of the second bay on
/// its side (even sockets front, odd sockets aft; a ship of one bay has none), and the drive is the
/// working parts of the fourth bay (or the last, if fewer), at most eight.
int gun_delay(const declared_ship& ship);
int gun_damage(const declared_ship& ship);
int power(const declared_ship& ship);
int shield_front(const declared_ship& ship);
int shield_back(const declared_ship& ship);
int drive_working(const declared_ship& ship);
} // namespace standard_ship

/// A ship written as text (JSON): the id fitted in each socket, which were hit, the spares by id
/// and the plating; `hull`, only for a ship with a hull that is worn (a ship read without it is
/// whole); and, only when a hit knocked out a part that is not the first its socket
/// takes, `lost`: the id each hit socket lost (a socket without one lost the first it takes, or
/// what it lost is not known). It reads back what it wrote, and refuses text that does not fit
/// the layout. A layout with `refit_saved` does not refuse a part in a socket that does not take
/// it: the part moves to an empty socket of its bay that does, one never hit before one that was,
/// or else to the spares, and is then also named in `loose`; and the mark of a hit that knocked
/// out a part the socket does not take is dropped.
std::string write_ship(const declared_ship& ship);
core::result<declared_ship> read_ship(std::shared_ptr<const ship_layout> layout,
                                      std::string_view text, std::vector<int>* loose = nullptr);

} // namespace starspeed::games::combat
