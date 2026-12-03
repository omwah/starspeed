#pragma once
// The page of The Long Ebb's ending: the sentences of the outcome the story reached, chosen by what
// the run did (the loans handed over, who was wronged, who was asked to take the ark in, how each
// people stands). The words are the game's own (`words/screens.json`, listed for the program in the
// `ending` of `content/screen_words.json`); this code only picks and joins them.
#include "games/common/campaign/ending_report.h"
#include "games/common/hooks/campaign_view.h"

#include <cstddef>
#include <string>
#include <vector>

namespace starspeed::games::long_ebb::ending {

/// Where each of the words is in the `ending` list (`tools/ending_words.py` writes the list in
/// this order).
namespace place {
inline constexpr std::size_t prompt = 0;
// Fair wind: the title, two lines, the Vellid, Orrow and Sesh lines (by treaty, then plain), the
// narration and the closing line.
inline constexpr std::size_t fair_title = 1, fair_page = 2, fair_peoples = 4, fair_narration = 10,
                             fair_closing = 11;
// Cast off: the title, two lines, five wrongs, what each people remembers, narration, closing.
inline constexpr std::size_t cast_title = 12, cast_page = 13, cast_wrongs = 15, cast_remembers = 20,
                             cast_narration = 23, cast_closing = 24;
// Wintering: the title, three lines for each of the Vellid, Orrow, Sesh and no shelter, the pod's
// line, the narration and the closing line.
inline constexpr std::size_t winter_title = 25, winter_pages = 26, winter_pod = 38,
                             winter_narration = 39, winter_closing = 40;
inline constexpr std::size_t count = 41;
} // namespace place

/// The name of the layout's outcome for the story's variant (0 wintering, 1 cast off, 2 fair wind).
const char* outcome_name(int variant);

/// The outcome of the run as the story has it, with its page written from `words` (none, or too
/// few: the outcome has only its name and number, and the ending shows the page its layout gives).
common::ending_outcome outcome_of(hooks::campaign_view& view,
                                  const std::vector<std::string>& words);

} // namespace starspeed::games::long_ebb::ending
