#include "games/long_ebb/long_ebb_ending.h"

#include "games/long_ebb/long_ebb_story.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace starspeed::games::long_ebb::ending {

namespace {

/// The three peoples, in the order the words give them (and their names in the species data).
constexpr std::array<std::string_view, 3> peoples{"vellid", "orrow", "sesh"};

/// A wrong the run may have done: the variable that says it was, and the people it was done to (a
/// chart shown to the Sesh wrongs the Vellid, whose it was).
struct wrong {
    const char* variable;
    std::size_t people;
};
/// The five wrongs, in the order the words give them.
constexpr std::array<wrong, 5> wrongs{{{"ebb.showed_chart", 0},
                                       {"ebb.oath_broken", 1},
                                       {"mod.long-ebb.fought_orrow", 1},
                                       {"mod.long-ebb.fought_sesh", 2},
                                       {"mod.long-ebb.stolen_weld", 1}}};

/// The value of a variable (0 if it is not there).
std::int64_t value_of(const hooks::variable_map& vars, const char* name) {
    const auto found = vars.find(name);
    return found == vars.end() ? 0 : found->second;
}

/// The words with each "%d" in them replaced by `day`.
std::string with_day(std::string words, std::int64_t day) {
    const auto number = std::to_string(day);
    for (auto at = words.find("%d"); at != std::string::npos;
         at = words.find("%d", at + number.size()))
        words.replace(at, 2, number);
    return words;
}

/// The sentences joined with a space, as one paragraph.
std::string joined(const std::vector<std::string>& sentences) {
    std::string out;
    for (const auto& s : sentences)
        out += (out.empty() ? "" : " ") + s;
    return out;
}

} // namespace

const char* outcome_name(int variant) {
    switch (variant) {
    case 2:
        return "fair_wind";
    case 1:
        return "cast_off";
    default:
        return "wintering";
    }
}

common::ending_outcome outcome_of(hooks::campaign_view& view,
                                  const std::vector<std::string>& words) {
    auto& vars = view.vars();
    common::ending_outcome out;
    out.variant = story::ending_variant(vars);
    out.name = outcome_name(out.variant);
    if (words.size() < place::count)
        return out;
    const auto day = story::day_in(view.world());
    out.prompt = words[place::prompt];
    if (out.variant == 2) {
        out.closing_title = words[place::fair_title];
        out.closing_line = words[place::fair_closing];
        out.narration = words[place::fair_narration];
        out.paragraphs = {with_day(words[place::fair_page], day), words[place::fair_page + 1]};
        // One line for each people, by whether it is bound to the ark by treaty.
        for (std::size_t i = 0; i < peoples.size(); ++i) {
            const int species = view.species_of(std::string(peoples[i]));
            const bool bound = species != hooks::no_species && view.treaty_with(species);
            out.paragraphs.push_back(words[place::fair_peoples + 2 * i + (bound ? 0 : 1)]);
        }
    } else if (out.variant == 1) {
        out.closing_title = words[place::cast_title];
        out.closing_line = words[place::cast_closing];
        out.narration = words[place::cast_narration];
        out.paragraphs = {with_day(words[place::cast_page], day), words[place::cast_page + 1]};
        // What was done wrong, then what each people it was done to remembers.
        std::vector<std::string> done, remembered;
        std::array<bool, 3> wronged{};
        for (std::size_t i = 0; i < wrongs.size(); ++i)
            if (value_of(vars, wrongs[i].variable) != 0) {
                done.push_back(words[place::cast_wrongs + i]);
                wronged[wrongs[i].people] = true;
            }
        for (std::size_t i = 0; i < peoples.size(); ++i)
            if (wronged[i])
                remembered.push_back(words[place::cast_remembers + i]);
        if (!done.empty())
            out.paragraphs.push_back(joined(done));
        if (!remembered.empty())
            out.paragraphs.push_back(joined(remembered));
    } else {
        out.closing_title = words[place::winter_title];
        out.closing_line = words[place::winter_closing];
        out.narration = words[place::winter_narration];
        // The people who took the ark in (`ebb.sheltered_by` is its species' number), or none.
        std::size_t page = peoples.size();
        const auto sheltered = value_of(vars, "ebb.sheltered_by");
        for (std::size_t i = 0; i < peoples.size(); ++i)
            if (sheltered != 0 && sheltered == view.species_of(std::string(peoples[i])))
                page = i;
        if (value_of(vars, story::ended_by_variable) ==
            static_cast<std::int64_t>(story::ended_by::lost))
            out.paragraphs.push_back(words[place::winter_pod]);
        for (std::size_t line = 0; line < 3; ++line)
            out.paragraphs.push_back(words[place::winter_pages + 3 * page + line]);
    }
    return out;
}

} // namespace starspeed::games::long_ebb::ending
