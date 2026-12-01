#pragma once
// The words and small tables of the screens round the flight: the cockpit's menus and pages, the
// file dialog, the status page, the star chart, a journey and the refit.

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

struct screen_words {
    menu_words menus;
    std::vector<std::string> file_dialog;
    status_page_words status;
    chart_words chart;
    journey_words journey;
    refit_words refit;
};

} // namespace starspeed::games::supply
