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

    std::vector<bay> bays;
    /// What a new ship is fitted with: for each bay, the id fitted in each socket in turn (empty:
    /// none). A bay's list may be shorter than its sockets: the rest are empty.
    std::vector<std::vector<std::string>> fitted;
    std::map<std::string, int> spares; ///< what a new ship carries as spares, by the item's id
    int plating = 0;                   ///< what a new ship carries as plating
    /// Which bay each value of a draw picks for a hit; empty: every bay is as likely as another.
    std::vector<int> hit_table;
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
    };
    std::shared_ptr<const ship_layout> layout;
    std::vector<std::vector<socket_state>> bays;
    std::vector<int> spares; ///< by item number
    int plating = 0;
    /// What took the last hit: a bay's number, or the number of bays for the plating and spares.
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
};

/// What a ship of a declared layout does when its game gives no rules of its own: simple arithmetic
/// that reads only how many sockets hold a working part.
namespace standard_ship {
/// The bay a hit is dealt to.
int pick_bay(const declared_ship& ship, core::rng& rng);
/// A hit: `amount` points knock out that many parts, one each, from a bay picked as above, then
/// plating, then the spares. Returns what found nothing to break. An `upsets` hit turns `amount`
/// parts of the bay over instead and returns `amount`.
int hit(declared_ship& ship, hit_effect effect, int amount, core::rng& rng);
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
/// and the plating. It reads back what it wrote, and refuses text that does not fit the layout.
std::string write_ship(const declared_ship& ship);
core::result<declared_ship> read_ship(std::shared_ptr<const ship_layout> layout,
                                      std::string_view text);

} // namespace starspeed::games::combat
