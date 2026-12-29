#pragma once
// The words and small tables of the screens round the flight: the cockpit's menus and pages, the
// file dialog, the status page, the star chart, a journey and the refit.

#include "core/words.h"

#include <array>
#include <string>
#include <vector>

namespace starspeed::games::supply {

/// Content a game does not have is empty.
struct menu_words {
    std::vector<std::string> cockpit; ///< the cockpit menus' title and choices
    /// The pages of words drawn in the cockpit (the credits first), each a list of lines.
    std::vector<std::vector<std::string>> pages;
};

struct status_page_words {
    std::vector<std::string> words;
    std::vector<std::string> congratulation; ///< the page for a cluster ready for its colony
    std::vector<int> goals, divisors;        ///< by cluster
    std::string icons_picture;
};

/// What the chart's page about a system is made of.
struct chart_information {
    std::vector<std::string> words, names;
    std::vector<int> planet_pictures; ///< the picture of each kind of planet
    std::string picture;              ///< the file the pictures are cut from
    /// Round each picture, its frame: left, top, right, bottom.
    std::vector<std::array<int, 4>> frames;
};

struct chart_words {
    std::vector<std::string> mine_refusals;
    /// The fuel needed, the fuel aboard, unknown, gathering.
    std::vector<std::string> labels;
    chart_information information;
};

struct journey_words {
    std::vector<std::string> lines;
    std::string teleported; ///< what the cockpit then says, in a game that says it
};

struct refit_words {
    std::string done;          ///< the line said when the refit ends
    std::string doors_picture; ///< the picture of the bay's doors
};

/// The words of the system page. A word left empty (or a list shorter than its places) is the
/// original games' own.
struct system_page_words {
    /// Before the owner's name, the kind of place, the position and the heading of the deposits
    /// ("OWNER: ", "STATUS: ", "POSITION: ", "DEPOSITS:").
    std::string owner, status, position, deposits;
    std::string nothing; ///< what is written when there are no deposits
    std::string nobody;  ///< the owner of a place that has none ("NONE")
    /// What the owner's name is where the player's own people hold a place. Empty: the original
    /// games' word on a page a game lays out, and no line of the owner on the default page.
    std::string player;
    /// The whole line of the owner of a place that has none, in place of `owner` and `nobody`; the
    /// menu then leaves out talking and trading there, whose lines name the owner (empty: neither).
    std::string unheld;
    std::vector<std::string> kinds; ///< home, colony and uninhabited places
    /// What each kind of deposit is called, by its number (the original games' "TYPE n").
    std::vector<std::string> deposit_kinds;
    std::string mined_mark; ///< after a deposit that is mined (" (MINED)")
    /// The six lines of the menu: what comes before the owner's name on talking and trading, then
    /// mining, flying, viewing the ship and leaving.
    std::vector<std::string> menu;
    /// What mining says: a deposit mined, no pods, nothing left to mine, mining not possible here.
    std::vector<std::string> messages;
    /// What a page that hides a system the ship has not been to says: the line in the place of
    /// the facts (a game that gives none says nothing there), then what stands for the owner's
    /// name on the talking and trading lines ("?" when not given). At most 2.
    std::vector<std::string> unvisited;
    std::vector<std::string>
        unscanned; ///< what stands for deposits not yet scanned, then for a scan refused
    /// What the game says of each system under its facts, by the system's index (a system without
    /// one, or with an empty one, has no description). At most 256.
    std::vector<std::string> descriptions;
};

/// The words of the trading page a pack gets by default, as they are where it gives none.
struct trade_page_words {
    std::string title = core::tr("trade_page.title"); ///< before the people's name, over a room
    // The one list's headings: the goods, how many the ship has (and the same in a small page),
    // what they pay, what they ask, and what is on the table.
    std::string goods = core::tr("trade_page.goods"), aboard = core::tr("trade_page.aboard"),
                aboard_short = core::tr("trade_page.aboard_short"),
                pays = core::tr("trade_page.pays"), asks = core::tr("trade_page.asks"),
                trade = core::tr("trade_page.trade");
    std::string give = core::tr("trade_page.give"),
                take = core::tr("trade_page.take"); ///< before how many of a good are on the table
    // Over the three parts of the framed page, and its two halves of the table.
    std::string you_have = core::tr("trade_page.you_have"),
                they_have = core::tr("trade_page.they_have"), table = core::tr("trade_page.table");
    std::string you_give = core::tr("trade_page.you_give"),
                you_take = core::tr("trade_page.you_take");
    std::string nothing =
        core::tr("trade_page.nothing"); ///< in a list or a half of the table with nothing in it
    std::string fuel = core::tr("trade_page.fuel");
    // What the page says of the deal: nothing on the table yet, fair, so much too little (before
    // and after the number), nothing taken for what is given, and not enough by a rule of theirs.
    std::string choose = core::tr("trade_page.choose"), fair = core::tr("trade_page.fair"),
                offer_more = core::tr("trade_page.offer_more"),
                offer_more_end = core::tr("trade_page.offer_more_end"),
                take_something = core::tr("trade_page.take_something"),
                want_more = core::tr("trade_page.want_more");
    std::string take_back = core::tr("trade_page.take_back"); ///< of a good on the table
    std::string done = core::tr("trade_page.done"),
                done_filled = core::tr("trade_page.done_filled");
    // Why a good does not go on the table.
    std::string not_bought = core::tr("trade_page.not_bought"),
                not_sold = core::tr("trade_page.not_sold"),
                none_left = core::tr("trade_page.none_left"),
                table_full = core::tr("trade_page.table_full"),
                tank_full = core::tr("trade_page.tank_full");
    std::string no_page = core::tr("trade_page.no_page");
    std::string deal = core::tr("trade_page.deal"), clear = core::tr("trade_page.clear"),
                leave = core::tr("trade_page.leave"); ///< the buttons
};

/// How many words the save and load dialog has (`screen_words::file_dialog`).
inline constexpr std::size_t file_dialog_words = 11;

struct screen_words {
    menu_words menus;
    /// The save and load dialog's: before the name typed (0), no saved game has the name (2), the
    /// game cannot be saved now (3), the page's titles as it saves (4) and loads (6), the file is
    /// no saved game (8), and the game could not be saved (10); the others are not shown.
    std::vector<std::string> file_dialog;
    status_page_words status;
    chart_words chart;
    journey_words journey;
    refit_words refit;
    system_page_words system_page;
    trade_page_words trade_page;
    /// What the screens call the species, from the first alien (species 2) on; a species left out
    /// is "SPECIES n".
    std::vector<std::string> species_names;
    /// The words of a game's own ending pages, as one list its rules read by place (at most 256
    /// words of at most 1000 bytes each). The original games have none.
    std::vector<std::string> ending;
    /// The words a game's own rules say (the lines of its console, the marks of its chart), as one
    /// list its rules read by place (at most 64 words of at most 200 bytes each). The original
    /// games have none.
    std::vector<std::string> rules;
};

} // namespace starspeed::games::supply
