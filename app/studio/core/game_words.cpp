#include "studio/core/game_words.h"

#include "games/common/screens/trade_page.h"
#include "games/common/sequence/menus.h"
#include "games/common/sequence/sequence.h"
#include "render/raster.h"
#include "studio/core/file_words.h"
#include "studio/core/json_edit.h"
#include "studio/core/ownership.h"
#include "studio/core/room_model.h"
#include "studio/core/system_file.h"
#include "studio/core/talk.h"
#include "studio/core/trade_page.h"
#include "studio/core/word_places.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <numeric>
#include <set>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

namespace {

// ---- the days words say ------------------------------------------------------------------------

/// A word of a text, in small letters.
struct token {
    std::size_t at = 0, end = 0;
    std::string word;
};

std::vector<token> tokens_of(std::string_view text) {
    std::vector<token> out;
    for (std::size_t i = 0; i < text.size();) {
        if (!std::isalnum(static_cast<unsigned char>(text[i]))) {
            ++i;
            continue;
        }
        token one{i, i, {}};
        while (one.end < text.size() && std::isalnum(static_cast<unsigned char>(text[one.end])))
            one.word +=
                static_cast<char>(std::tolower(static_cast<unsigned char>(text[one.end++])));
        // (A place the game fills in, as the 0 of `[0`, is no number.)
        if (i > 0 && (text[i - 1] == '%' || text[i - 1] == '[' || text[i - 1] == '{'))
            one.word.clear();
        i = one.end;
        out.push_back(std::move(one));
    }
    return out;
}

/// The number the words from `at` say, and how many words it is; none where they say none.
std::optional<std::pair<int, std::size_t>> number_at(const std::vector<token>& words,
                                                     std::size_t at) {
    static constexpr std::string_view small[] = {
        "zero",     "one",     "two",     "three",     "four",     "five",    "six",
        "seven",    "eight",   "nine",    "ten",       "eleven",   "twelve",  "thirteen",
        "fourteen", "fifteen", "sixteen", "seventeen", "eighteen", "nineteen"};
    static constexpr std::string_view tens[] = {"twenty", "thirty",  "forty",  "fifty",
                                                "sixty",  "seventy", "eighty", "ninety"};
    if (at >= words.size() || words[at].word.empty())
        return std::nullopt;
    const auto& word = words[at].word;
    if (word.size() <= 5 && std::ranges::all_of(word, [](char c) { return c >= '0' && c <= '9'; }))
        return std::pair{std::stoi(word), std::size_t{1}};
    const auto units = [&](std::string_view one) {
        const auto found = std::ranges::find(small, one);
        return found == std::end(small) ? -1 : static_cast<int>(found - std::begin(small));
    };
    if (const int found = units(word); found >= 0)
        return std::pair{found, std::size_t{1}};
    const auto ten = std::ranges::find(tens, word);
    if (ten == std::end(tens))
        return std::nullopt;
    const int value = static_cast<int>(ten - std::begin(tens)) * 10 + 20;
    const int more = at + 1 < words.size() ? units(words[at + 1].word) : -1;
    if (more > 0 && more < 10)
        return std::pair{value + more, std::size_t{2}};
    return std::pair{value, std::size_t{1}};
}

/// A star system as the days are compared with it.
struct system_days {
    std::string name;
    std::vector<std::pair<std::string, int>> fields; ///< its values that are days, but for 0
};

std::vector<system_days> system_days_of(const held_game& game) {
    std::vector<system_days> out;
    for (const auto& place : systems_of(game)) {
        const auto& system = place.in(game);
        system_days made{system.name, {}};
        for (const auto& [name, value] : system.fields)
            if (value > 0 && (name.ends_with("_on") || name.find("day") != std::string::npos))
                made.fields.emplace_back(name, value);
        out.push_back(std::move(made));
    }
    return out;
}

/// The days `text` says; those in a sentence that names a system, or in words of the system
/// `about`, are compared with it.
std::vector<said_day> days_in(const std::string& text, const std::vector<system_days>& systems,
                              const std::string& about) {
    std::vector<said_day> out;
    const auto words = tokens_of(text);
    for (std::size_t i = 0; i < words.size(); ++i) {
        const auto& word = words[i].word;
        std::optional<int> day;
        bool date = false;
        if (word == "day")
            if (const auto number = number_at(words, i + 1)) {
                day = number->first;
                date = true;
            }
        // (A number of days: one day in words may be any day.)
        if (!day && (word == "days" || word == "day") && i > 0)
            for (const std::size_t back : {std::size_t{2}, std::size_t{1}})
                if (!day && i >= back)
                    if (const auto number = number_at(words, i - back);
                        number && number->second == back &&
                        (number->first != 1 || words[i - back].word == "1"))
                        day = number->first;
        if (!day)
            continue;
        said_day made{*day, {}, {}, 0, {}};
        if (date) {
            // (In the sentence, the system named last before the day, else the first after it.)
            const auto ends = ".!?;";
            const auto start = text.find_last_of(ends, words[i].at);
            const auto from = start == std::string::npos ? 0 : start + 1;
            const auto to = std::min(text.find_first_of(ends, words[i].at), text.size());
            const system_days* of = nullptr;
            std::size_t best = 0;
            for (const auto& system : systems) {
                if (system.name.empty())
                    continue;
                for (auto at = text.find(system.name, from); at < to;
                     at = text.find(system.name, at + 1)) {
                    if (!has_word(std::string_view(text).substr(from, to - from), system.name))
                        break;
                    const bool before = at < words[i].at;
                    if (!of || (before && (best > words[i].at || at > best)) ||
                        (!before && best > words[i].at && at < best)) {
                        of = &system;
                        best = at;
                    }
                }
            }
            if (!of)
                for (const auto& system : systems)
                    if (!about.empty() && system.name == about)
                        of = &system;
            if (of) {
                made.system = of->name;
                for (const auto& [field, value] : of->fields)
                    if (!made.agrees.value_or(false)) {
                        made.field = field;
                        made.now = value;
                        made.agrees = value == made.day;
                    }
            }
        }
        out.push_back(std::move(made));
    }
    return out;
}

// ---- the room for words ------------------------------------------------------------------------

/// The words with what the game fills in as wide as it may be: two figures, the longest name.
std::string filled(const std::string& words, const std::string& name, const std::string& pilot) {
    std::string out;
    for (std::size_t i = 0; i < words.size(); ++i) {
        if (words[i] == '%') {
            auto end = i + 1;
            while (end < words.size() && std::isdigit(static_cast<unsigned char>(words[end])))
                ++end;
            if (end < words.size() && (words[end] == 'd' || words[end] == 's')) {
                out += words[end] == 'd' ? "40" : name;
                i = end;
                continue;
            }
        }
        if (words[i] == '{')
            if (const auto end = words.find('}', i); end != std::string::npos) {
                out += words.substr(i, end + 1 - i) == "{pilot}" ? pilot : "40";
                i = end;
                continue;
            }
        if (words[i] == '[' && i + 1 < words.size() &&
            std::isdigit(static_cast<unsigned char>(words[i + 1])))
            continue; // (a figure of a conversation, as `[0`)
        out += words[i];
    }
    return out;
}

struct room {
    const content::font* font = nullptr;
    int width = 0, lines = 1;
};

/// What the words of a pack are measured with.
class measurer {
public:
    measurer(const project& pack, const held_game& game) : pack_(pack), game_(game) {
        const auto longer = [](std::string& so_far, const std::string& name) {
            if (name.size() > so_far.size())
                so_far = name;
        };
        for (const auto& system : systems_of(game))
            longer(longest_, system.in(game).name);
        for (const auto& name : game.content->screens().species_names)
            longer(people_, name), longer(longest_, name);
        longer(people_, game.content->screens().system_page.nobody);
        if (const auto text = game.texts->find("pilot.json"); text != game.texts->end())
            for (const auto& [at, name] : texts_at("pilot.json", text->second, "names"))
                longer(pilot_, name);
        if (pilot_.empty())
            pilot_ = "Pilot";
        if (const auto text = game.texts->find("menus.json"); text != game.texts->end())
            if (auto read = games::sequence::read_menus(text->second, "menus.json"))
                menus_ = std::move(*read);
    }

    core::result<void> read_rooms() {
        auto rooms = word_rooms_of(pack_);
        if (!rooms)
            return std::unexpected(rooms.error());
        rooms_ = std::move(*rooms);
        return {};
    }

    /// How the words of a member fit; none where the room is not known.
    std::optional<word_fit> fit(const word_member& one, shown_in in) {
        std::optional<word_fit> out;
        const auto take = [&](const std::optional<word_fit>& made) {
            if (made && (!out || !made->fits || made->letters < out->letters))
                if (!out || out->fits || !made->fits)
                    out = made;
        };
        for (const auto& asked : rooms_)
            if (const auto place = parts_of_place(asked.words).second;
                touches(asked.words, one.place.file, one.place.at) &&
                place_parts(one.place.at).size() >= place_parts(place).size())
                take(measured(one.words, {font(asked.font, asked.size), asked.width, asked.lines}));
        if (in == shown_in::trade_line) {
            if (const auto held = trade_line_room(game_))
                take(measured(one.words, {font(held->font, held->size), held->width, 1}));
        } else if (in == shown_in::people_menu) {
            take(measured(one.words + people_, room_of(one, in)));
        } else {
            take(measured(one.words, room_of(one, in)));
        }
        return out;
    }

    /// How many captions what is said in the conversation of the file makes; none where the pack
    /// shows no captions.
    std::optional<int> captions(const word_member& one) {
        if (!talks_read_) {
            talks_read_ = true;
            if (const auto all = talk::list(pack_))
                for (const auto& each : *all)
                    if (const auto held = talk::load(pack_, each.name);
                        held && held->caption_width > 0)
                        talks_.emplace(each.words_file,
                                       std::pair{held->caption_width, held->talk_font});
        }
        const auto held = talks_.find(one.place.file);
        if (held == talks_.end())
            return std::nullopt;
        const auto* fonts = fonts_of("talk");
        if (!fonts || fonts->empty())
            return std::nullopt;
        const auto index =
            std::min<std::size_t>(static_cast<std::size_t>(held->second.second), fonts->size() - 1);
        return (lines_of_words(one.words, {&(*fonts)[index], held->second.first, 1}) + 1) / 2;
    }

private:
    const std::vector<content::font>* fonts_of(const std::string& name) {
        auto found = fonts_.find(name);
        if (found == fonts_.end()) {
            auto read = game_.content->fonts(name);
            found =
                fonts_.emplace(name, read ? std::move(*read) : std::vector<content::font>{}).first;
        }
        return &found->second;
    }
    const content::font* font(const std::string& name, int size) {
        const auto* const all = fonts_of(name);
        return size >= 0 && static_cast<std::size_t>(size) < all->size()
                   ? &(*all)[static_cast<std::size_t>(size)]
                   : nullptr;
    }

    room room_of(const word_member& one, shown_in in) {
        // (The game's own lettering is the second of its body fonts, and the first is the small one
        // of the cockpit's messages.)
        if (in == shown_in::message_bar) {
            const auto cockpit = game_.content->cockpit_layout();
            return cockpit ? room{font("body", 0), cockpit->message.clear.w, 1} : room{};
        }
        if (in == shown_in::menu_line || in == shown_in::menu_words) {
            const auto parts = place_parts(one.place.at);
            const auto* const page = parts.size() > 3 ? menus_.page(parts[1]) : nullptr;
            if (!page)
                return {};
            if (in == shown_in::menu_line)
                return {font("body", 1), page->width, 1};
            const auto index = static_cast<std::size_t>(std::stoul(parts[3]));
            if (index >= page->words.size())
                return {};
            const auto& words = page->words[index];
            using games::sequence::align;
            const int right = page->space.width - words.x;
            return {font("body", 1),
                    words.place == align::left    ? right
                    : words.place == align::right ? words.x
                                                  : 2 * std::min(words.x, right),
                    1};
        }
        if (!game_.content->gives_system_view())
            return {};
        const auto& page = game_.content->system_view();
        const auto* const face =
            font("body", page.font == games::screens::system_view_layout::body_font::small ? 0 : 1);
        if (in == shown_in::system_menu || in == shown_in::people_menu) {
            const auto parts = place_parts(one.place.at);
            const auto line = parts.back();
            if (std::ranges::any_of(page.left_out,
                                    [&](int left) { return std::to_string(left) == line; }))
                return {};
            return {face, page.menu.width - 4, 1};
        }
        if (in == shown_in::description)
            return page.description
                       ? room{face, page.description->width, std::max(1, page.description->lines)}
                       : room{};
        if (in == shown_in::system_line) {
            const auto& frame = page.frame;
            const bool framed =
                frame.w > 0 && page.message.x >= frame.x && page.message.x < frame.x + frame.w;
            return {face, (framed ? frame.x + frame.w : page.space.width) - page.message.x, 1};
        }
        return {};
    }

    static int lines_of_words(const std::string& words, const room& in) {
        int lines = 1;
        std::string line, word;
        const auto take = [&] {
            if (word.empty())
                return;
            const auto both = line.empty() ? word : line + " " + word;
            if (!line.empty() && render::raster::text_width(*in.font, both) > in.width) {
                ++lines;
                line = word;
            } else {
                line = both;
            }
            word.clear();
        };
        for (const char c : words)
            if (c == ' ')
                take();
            else
                word += c;
        take();
        return lines;
    }

    std::optional<word_fit> measured(const std::string& words, const room& in) const {
        if (!in.font || in.width <= 0)
            return std::nullopt;
        const auto text = filled(words, longest_, pilot_);
        const int wide = render::raster::text_width(*in.font, text);
        if (wide <= 0)
            return std::nullopt;
        word_fit out;
        out.lines = in.lines;
        out.fits = in.lines == 1 ? wide <= in.width : lines_of_words(text, in) <= in.lines;
        out.letters =
            static_cast<int>(static_cast<long long>(words.size()) * in.width * in.lines / wide);
        // (Lines are broken between words, so not quite all of their width is used.)
        if (!out.fits)
            out.letters = std::min(out.letters, static_cast<int>(words.size()) - 1);
        return out;
    }

    const project& pack_;
    const held_game& game_;
    std::string longest_, people_, pilot_;
    std::vector<word_room> rooms_;
    std::map<std::string, std::vector<content::font>> fonts_;
    std::map<std::string, std::pair<int, int>> talks_;
    bool talks_read_ = false;
    games::sequence::menus menus_;
};

// ---- the words ---------------------------------------------------------------------------------

/// Whether a text of a script is one the player may read: a few words, and no name of a file.
bool said_in_script(const std::string& words) {
    const auto parts = tokens_of(words);
    return parts.size() > 1 && words.find(' ') != std::string::npos &&
           words.find('\n') == std::string::npos && words.find('=') == std::string::npos &&
           std::ranges::count_if(parts, [](const token& one) {
               return one.word.size() > 1 &&
                      std::isalpha(static_cast<unsigned char>(one.word.front()));
           }) > 1;
}

bool passed_over(const std::string& path) {
    return path.starts_with("tools/") || path.starts_with("tests/") ||
           path.starts_with("recordings/") || path.starts_with("scripts/studio/");
}

} // namespace

bool game_word::alike() const {
    return std::ranges::all_of(at, [&](const word_member& one) { return one.words == words; });
}

bool game_word::matches(const std::string& small) const {
    const auto has = [&](const std::string& text) {
        return in_small_letters(text).find(small) != std::string::npos;
    };
    return has(words) || has(shows) || std::ranges::any_of(at, [&](const word_member& one) {
               return has(one.words) || has(told_place(one.place));
           });
}

core::result<std::vector<game_word>> words_of(const project& pack, const held_game& game) {
    const auto makers = makers_of(pack);
    if (!makers)
        return std::unexpected(makers.error());
    const auto same = same_words_of(pack);
    if (!same)
        return std::unexpected(same.error());
    // (The game reads only what it needs to begin: the talks, pages and scripts are read here, with
    // the changes that `game` was read with.)
    for (const auto& file : pack.files())
        if (!passed_over(file) && (file.ends_with(".lua") || has_word_places(file)) &&
            !game.texts->contains(file))
            // (One that cannot be read, or that a mod of the pack has another of, is not listed.)
            (void)game.files->read(file);
    measurer measure(pack, game);
    if (auto ok = measure.read_rooms(); !ok)
        return std::unexpected(ok.error());

    struct entry {
        word_member member;
        shown_in in = shown_in::unknown;
        std::size_t file = 0;
    };
    std::vector<entry> all;
    std::map<word_at, std::size_t> by_place;
    std::map<std::string, std::string> why_file; // (why the words of a file cannot be changed)
    std::vector<std::string> system_names;
    for (const auto& place : systems_of(game))
        if (place.cluster == systems_of(game).front().cluster)
            system_names.push_back(place.in(game).name);
    const auto maker_of = [&](const std::string& file, const std::string& at) {
        for (const auto& tool : *makers)
            for (const auto& write : tool.writes)
                if (const auto [path, key] = parts_of_place(write);
                    names_path(path, file) && (key.empty() || touches(key, "", at)))
                    return tool.run;
        return std::string();
    };
    std::map<std::string, std::vector<std::pair<std::string, std::string>>> scripts;
    std::size_t number = 0;
    for (const auto& [file, text] : *game.texts) {
        ++number;
        if (passed_over(file))
            continue;
        if (file.ends_with(".lua")) {
            for (auto& [at, words] : texts_at(file, text)) {
                if (said_in_script(words)) {
                    by_place.emplace(word_at{file, at}, all.size());
                    all.push_back({{{file, at}, words, {}, false, maker_of(file, at)},
                                   shown_in::unknown,
                                   number});
                }
                scripts[file].emplace_back(at, std::move(words));
            }
            continue;
        }
        if (!has_word_places(file))
            continue;
        const auto doc = parse_json(text);
        if (!doc)
            continue;
        if (file.starts_with("rooms/"))
            if (const auto by = room_made_by(pack, file, text))
                why_file[file] = "The room is made by " + *by +
                                 ", which would write over the change. Change the words there, or "
                                 "take the room over with the command room.take_over.";
        // (The game looks into every file of clusters/ for the place it begins at, and has systems
        // of the numbered ones alone.)
        const bool read =
            file.starts_with("clusters/")
                ? std::ranges::any_of(game.clusters,
                                      [&](const auto& one) {
                                          return file ==
                                                 "clusters/" + std::to_string(one.first) + ".json";
                                      })
                : !is_data_file(file) || game.asked.contains(vfs::normalise_path(file));
        if (!read)
            why_file[file] =
                "The game does not read " + file + ", so a change of its words would do nothing.";
        for (auto& one : words_in(file, *doc)) {
            if (one.in == shown_in::description) {
                const auto index = std::stoul(place_parts(one.at).back());
                one.shows =
                    "What the page of the system " +
                    (index < system_names.size() ? system_names[index] : std::to_string(index)) +
                    " says of it.";
            }
            by_place.emplace(word_at{file, one.at}, all.size());
            all.push_back({{{file, one.at},
                            std::move(one.words),
                            std::move(one.shows),
                            one.known,
                            maker_of(file, one.at)},
                           one.in,
                           number});
        }
    }

    // The places that have the same words are one row.
    const auto links = links_of(*makers, *same, [&](const std::string& file) {
        const auto found = game.texts->find(file);
        return found == game.texts->end() ? nullptr : &found->second;
    });
    std::vector<std::size_t> group(all.size());
    const auto place_for = [&](const word_at& place) -> std::optional<std::size_t> {
        if (const auto found = by_place.find(place); found != by_place.end())
            return found->second;
        // (A short text of a script that a tool copies there.)
        const auto script = scripts.find(place.file);
        if (script == scripts.end())
            return std::nullopt;
        for (const auto& [at, words] : script->second)
            if (at == place.at) {
                by_place.emplace(place, all.size());
                group.push_back(all.size());
                all.push_back(
                    {{place, words, {}, false, maker_of(place.file, at)}, shown_in::unknown, 0});
                return all.size() - 1;
            }
        return std::nullopt;
    };
    std::iota(group.begin(), group.end(), std::size_t{0});
    const auto root = [&](std::size_t one) {
        while (group[one] != one)
            one = group[one] = group[group[one]];
        return one;
    };
    for (const auto& link : links) {
        const auto from = place_for(link.from), to = place_for(link.to);
        if (!from || !to)
            continue;
        const auto a = root(*from), b = root(*to);
        if (a != b)
            group[std::max(a, b)] = std::min(a, b);
    }
    std::map<std::size_t, std::vector<std::size_t>> rows;
    for (std::size_t i = 0; i < all.size(); ++i)
        rows[root(i)].push_back(i);

    const auto systems = system_days_of(game);
    std::vector<game_word> out;
    for (auto& [first, members] : rows) {
        const auto worth = [&](std::size_t i) {
            const auto& one = all[i].member;
            return (one.made_by.empty() ? 4 : 0) + (one.known ? 2 : 0) +
                   (one.place.file.ends_with(".lua") ? 0 : 1);
        };
        std::ranges::stable_sort(members, std::greater<>(), worth);
        game_word made;
        made.words = all[members.front()].member.words;
        std::string about;
        for (const auto i : members) {
            const auto& one = all[i];
            if (made.shows.empty() && one.member.known)
                made.shows = one.member.shows;
            if (one.in == shown_in::description) {
                const auto index = std::stoul(place_parts(one.member.place.at).back());
                about = index < system_names.size() ? system_names[index] : std::string();
            }
            if (one.in == shown_in::talk)
                made.captions = measure.captions(one.member);
            if (const auto fit = measure.fit(one.member, one.in);
                fit && (!made.fit || (made.fit->fits && !fit->fits) ||
                        (made.fit->fits == fit->fits && fit->letters < made.fit->letters)))
                made.fit = fit;
            made.at.push_back(one.member);
        }
        const auto& main = made.at.front();
        if (made.shows.empty())
            for (const auto& one : made.at)
                if (one.place.file.ends_with(".lua") && !one.made_by.empty())
                    made.shows = "Shown by the scripts that read " + one.place.file + ".";
        if (made.shows.empty())
            made.shows = main.place.file.ends_with(".lua")
                             ? "Said by the script " + main.place.file + "."
                             : main.shows;
        if (main.place.file.ends_with(".lua") && main.made_by.empty())
            made.why_not = "The words are in a script that a person wrote, which the studio only "
                           "reads. Change them in " +
                           main.place.file + ".";
        else if (!main.made_by.empty())
            made.why_not = "The tool '" + main.made_by + "' writes " + main.place.file +
                           " and makes these words. Change them in the tool or in what it reads, "
                           "and run it again in the pack's folder.";
        // (All the places are changed together, so one that cannot be keeps the others as they
        // are.)
        for (const auto& one : made.at)
            if (const auto why = why_file.find(one.place.file);
                made.why_not.empty() && one.made_by.empty() && why != why_file.end())
                made.why_not = why->second;
        made.days = days_in(made.words, systems, about);
        out.push_back(std::move(made));
    }
    std::map<std::string, std::vector<std::size_t>> by_words;
    for (std::size_t i = 0; i < out.size(); ++i)
        by_words[out[i].words].push_back(i);
    for (const auto& [words, those] : by_words)
        for (const auto i : those)
            for (const auto j : those)
                if (i != j)
                    out[i].also.push_back(out[j].at.front().place);
    return out;
}

std::string room_words(const game_word& one) {
    if (one.captions)
        return *one.captions == 1 ? "It is shown in one caption."
                                  : "It is shown in " + std::to_string(*one.captions) +
                                        " captions, one after another.";
    if (!one.fit)
        return "The studio does not know how much room there is. Look at them in the game.";
    const auto& fit = *one.fit;
    const std::string has = std::to_string(one.words.size()) +
                            (one.words.size() == 1 ? " letter" : " letters"),
                      room = "about " + std::to_string(fit.letters) +
                             (fit.lines == 1 ? " on the line."
                                             : " on the " + std::to_string(fit.lines) + " lines.");
    return fit.fits ? "They fit: they have " + has + ", and there is room for " + room
                    : "They do not fit: they have " + has + ", and there is room for " + room;
}

std::string told_place(const word_at& place) {
    return place.file + "#" + place.at;
}

const game_word* word_called(const std::vector<game_word>& all, const project& pack,
                             const std::string& place) {
    const auto [file, given] = parts_of_place(place);
    // (A thing of a list may be called by its id: the words' own places have its number.)
    std::string at(given);
    if (const auto text = pack.read(std::string(file)); text && *text && file.ends_with(".json"))
        if (const auto held = json_at(**text, given); held && held->is_string())
            if (const auto found = texts_at(file, **text, given); found.size() == 1)
                at = found.front().first;
    for (const auto& one : all)
        for (const auto& member : one.at)
            if (member.place.file == file && (member.place.at == at || member.place.at == given))
                return &one;
    return nullptr;
}

std::optional<std::string> no_room_on_page(const held_game& game, const std::string& file,
                                           const std::string& was, const std::string& now) {
    struct shown {
        std::string words;
        int room = 0;
    };
    const auto on_page = [](int x, games::sequence::align place, int width) {
        using games::sequence::align;
        return place == align::left    ? width - x
               : place == align::right ? x
                                       : 2 * std::min(x, width - x);
    };
    const auto shown_by = [&](const std::string& text) {
        std::vector<shown> out;
        if (file == "menus.json") {
            if (const auto menus = games::sequence::read_menus(text, file))
                for (const auto& [name, page] : menus->pages) {
                    for (const auto& one : page.words)
                        out.push_back({one.words, on_page(one.x, one.place, page.space.width)});
                    for (const auto& one : page.choices)
                        out.push_back({one.label, page.width});
                }
        } else if (file.starts_with("sequences/")) {
            if (const auto read = games::sequence::read_sequence(text, file))
                for (const auto& step : read->steps)
                    if (step.what == games::sequence::step::kind::text)
                        out.push_back({step.name, on_page(step.x, step.place, read->space.width)});
        }
        return out;
    };
    const auto before = shown_by(was), after = shown_by(now);
    if (after.empty())
        return std::nullopt;
    const auto fonts = game.content->fonts("body");
    if (!fonts || fonts->size() < 2)
        return std::nullopt;
    for (std::size_t i = 0; i < after.size(); ++i) {
        const auto& [words, room] = after[i];
        const int wide = render::raster::text_width((*fonts)[1], words);
        if (wide <= room || (i < before.size() && before[i].words == words))
            continue;
        const auto fit = std::clamp<long long>(static_cast<long long>(words.size()) * room / wide,
                                               0, static_cast<long long>(words.size()) - 1);
        return "the words \"" + words + "\" are too long for their line in " + file +
               ": there is room for about " + std::to_string(fit) + " letters, and they have " +
               std::to_string(words.size()) + ". Give shorter words.";
    }
    return std::nullopt;
}

std::optional<std::string> letters_fault(const std::string& words, const std::string& example) {
    for (std::size_t i = 0; i < words.size(); ++i) {
        const auto c = static_cast<unsigned char>(words[i]);
        if (c >= 0x20 && c < 0x7f)
            continue;
        std::size_t end = i + 1;
        while (end < words.size() && (static_cast<unsigned char>(words[end]) & 0xC0) == 0x80)
            ++end;
        // (A control character is not shown: it would break the sentence too.)
        return (c < 0x20 || c == 0x7f
                    ? std::string("The name has a character that is no letter or sign")
                    : "The name has a character the game cannot show: '" +
                          words.substr(i, end - i) + "'") +
               ". Only plain English letters, digits, spaces and punctuation can be used, for "
               "example " +
               example + ".";
    }
    if (const auto at = words.find_first_of("%{["); at != std::string::npos)
        return std::string("The name must not have the sign ") + words[at] +
               ", because the game reads %, { and [ as the place of something it fills in. Leave "
               "the sign out, for example " +
               example + ".";
    return std::nullopt;
}

std::optional<std::string> words_fault(const std::string& was, const std::string& now,
                                       bool in_talk) {
    if (now.find_first_not_of(' ') == std::string::npos)
        return "The words must not be empty. Give at least one letter, for example text=\"The "
               "fleet has gone.\"";
    for (std::size_t i = 0; i < now.size(); ++i) {
        const auto c = static_cast<unsigned char>(now[i]);
        if (c == '\n' || c == '\r')
            return "The words must be one line, without a line break. The game breaks them itself "
                   "where they need more lines. For example text=\"The fleet has gone.\"";
        if (c >= 0x20 && c < 0x7f)
            continue;
        std::size_t end = i + 1;
        while (end < now.size() && (static_cast<unsigned char>(now[end]) & 0xC0) == 0x80)
            ++end;
        return "The words have a character the game cannot show: '" + now.substr(i, end - i) +
               "'. Only plain English letters, digits, spaces and punctuation can be used, for "
               "example ' and \" in place of curly quotes.";
    }
    const auto marks = [&](const std::string& words) {
        // (Those of `%`, which the game fills in in their order, and the others in any.)
        std::pair<std::vector<std::string>, std::vector<std::string>> out;
        for (std::size_t i = 0; i < words.size(); ++i) {
            if (words[i] == '%') {
                auto end = i + 1;
                while (end < words.size() && std::isdigit(static_cast<unsigned char>(words[end])))
                    ++end;
                if (end < words.size() && std::isalpha(static_cast<unsigned char>(words[end])))
                    ++end;
                out.first.push_back(words.substr(i, end - i));
            } else if (words[i] == '{') {
                const auto end = std::min(words.find('}', i), words.size() - 1);
                out.second.push_back(words.substr(i, end + 1 - i));
            } else if (in_talk && words[i] == '[') {
                out.second.push_back(words.substr(i, 2));
            }
        }
        std::ranges::sort(out.second);
        return out;
    };
    const auto had = marks(was), has = marks(now);
    if (had == has)
        return std::nullopt;
    std::vector<std::string> kept = had.first;
    kept.insert(kept.end(), had.second.begin(), had.second.end());
    if (kept.empty())
        return std::string("The game reads ") + (in_talk ? "%, { and [" : "% and {") +
               " as the place of something it fills in, and these words have no such place. Leave "
               "the sign out, for example write \"15 percent\".";
    return "The words must keep " + listed(kept) +
           (kept.size() == 1 ? ", because the game puts a name or a number in its place."
                             : ", in this order and no others, because the game puts names and "
                               "numbers in their place.") +
           " The words are now \"" + was + "\"";
}

std::vector<std::string> days_wrong(const std::vector<game_word>& all, const std::string& system) {
    std::vector<std::string> out;
    for (const auto& one : all)
        for (const auto& day : one.days) {
            if (day.agrees.value_or(true) || (!system.empty() && day.system != system))
                continue;
            out.push_back("The words \"" + shortened(one.words) + "\" say day " +
                          std::to_string(day.day) + " of " + day.system + ", and its " + day.field +
                          " is " + std::to_string(day.now) + ". " +
                          (one.why_not.empty() ? "Change them with words.set place=" +
                                                     told_place(one.at.front().place) + "."
                                               : one.why_not));
        }
    return out;
}

} // namespace starspeed::studio
