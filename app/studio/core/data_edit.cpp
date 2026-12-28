#include "studio/core/data_edit.h"

#include "core/bytes.h"
#include "core/sha256.h"
#include "studio/core/feel_facts.h"
#include "studio/core/file_words.h"
#include "studio/core/game_words.h"
#include "studio/core/json_edit.h"
#include "studio/core/made_files.h"
#include "studio/core/pack_lists.h"

#include <algorithm>
#include <cctype>
#include <set>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

std::string in_small_letters(std::string_view text) {
    std::string out(text);
    for (auto& c : out)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

std::string listed(const std::vector<std::string>& names) {
    std::string out;
    for (const auto& one : names)
        out += (out.empty() ? "" : ", ") + one;
    return out;
}

std::string people_words(const held_game& game, int number) {
    const auto& names = game.content->screens().species_names;
    const auto at = static_cast<std::size_t>(number - 2);
    if (number >= 2 && at < names.size() && !names[at].empty())
        return names[at];
    return game.species_name(number);
}

bool whole_from(const json& value, long long least, long long most) {
    if (value.is_number_unsigned())
        return value.get<unsigned long long>() <=
                   static_cast<unsigned long long>(std::max(most, 0LL)) &&
               static_cast<long long>(value.get<unsigned long long>()) >= least && most >= 0;
    return value.is_number_integer() && value.get<long long>() >= least &&
           value.get<long long>() <= most;
}

void tell_source(json& out, const held_game& game, const std::string& file) {
    if (!from_program(game, file))
        return;
    out["from_program"] = true;
    out["note"] = "The pack has no " + file +
                  ", so these values are those of the program's own copy of that file.";
}

std::vector<argument> with_data_arguments(std::vector<argument> takes) {
    takes.push_back(
        {"preview", type::flag, false, "true: only tell what would change, and change nothing"});
    takes.push_back({"breaks_saves", type::flag, false,
                     "true: make the change even if saved games then no longer load. Ask the "
                     "person whose pack it is before giving it"});
    return takes;
}

core::result<std::string> data_edit::text(const std::string& file) const {
    if (const auto found = texts_.find(file); found != texts_.end())
        return found->second;
    if (const auto found = read_.find(file); found != read_.end())
        return found->second;
    auto now = text_of(on_.pack, file);
    if (now)
        read_.emplace(file, *now);
    return now;
}

void data_edit::make(const std::string& file, std::string text) {
    note(file, "", nullptr, json::parse(text, nullptr, false));
    texts_[file] = std::move(text);
}

json data_edit::value(const std::string& file, const std::string& at) const {
    const auto now = text(file);
    if (!now)
        return nullptr;
    const auto found = json_at(*now, at);
    return found ? *found : json(nullptr);
}

void data_edit::note(const std::string& file, const std::string& at, json was, json now) {
    for (auto& one : changes_)
        if (one.file == file && one.at == at) {
            one.now = std::move(now);
            return;
        }
    changes_.push_back({file, at, std::move(was), std::move(now)});
}

core::result<void> data_edit::set(const std::string& file, const std::string& at,
                                  const json& value) {
    auto now = text(file);
    if (!now)
        return std::unexpected(now.error());
    const auto old = json_at(*now, at);
    if (old && *old == value)
        return {};
    const auto parts = place_parts(at);
    for (std::size_t count = 1; count < parts.size(); ++count)
        if (const auto parent = place_of_parts(parts, count); !json_at(*now, parent)) {
            auto made = json_set(*now, parent, json::object());
            if (!made)
                return core::fail(made.error().code, file + ": " + made.error().message + ".");
            now = std::move(*made);
        }
    auto made = json_set(*now, at, value);
    if (!made)
        return core::fail(made.error().code, file + ": " + made.error().message + ".");
    texts_[file] = std::move(*made);
    note(file, at, old ? *old : json(nullptr), value);
    return {};
}

core::result<void> data_edit::append(const std::string& file, const std::string& list,
                                     const json& value) {
    const auto now = text(file);
    if (!now)
        return std::unexpected(now.error());
    const auto held = json_at(*now, list);
    auto made = held && held->is_array()
                    ? json_set(*now, list + "/-", value)
                    : core::fail(core::errc::not_found, "there is no list at " + list);
    if (!made)
        return core::fail(made.error().code, file + ": " + made.error().message + ".");
    texts_[file] = std::move(*made);
    note(file, list + "/" + std::to_string(held->size()), nullptr, value);
    return {};
}

core::result<void> data_edit::append_alike(const std::string& file, const std::string& list,
                                           const json& value) {
    const auto now = text(file);
    if (!now)
        return std::unexpected(now.error());
    const auto held = json_at(*now, list);
    auto made = json_append_alike(*now, list, value);
    if (!made)
        return core::fail(made.error().code, file + ": " + made.error().message + ".");
    texts_[file] = std::move(*made);
    note(file, list + "/" + std::to_string(held->size()), nullptr, value);
    return {};
}

core::result<void> data_edit::replace(const std::string& file, const std::string& list,
                                      std::size_t first, std::size_t count,
                                      const std::vector<json>& values) {
    const auto now = text(file);
    if (!now)
        return std::unexpected(now.error());
    const auto old = json_at(*now, list);
    auto made = json_replace(*now, list, first, count, values);
    if (!made)
        return core::fail(made.error().code, file + ": " + made.error().message + ".");
    texts_[file] = std::move(*made);
    note(file, list, old ? *old : json(nullptr), value(file, list));
    return {};
}

core::result<void> data_edit::remove(const std::string& file, const std::string& at, bool emptied) {
    auto now = text(file);
    if (!now)
        return std::unexpected(now.error());
    const auto old = json_at(*now, at);
    if (!old)
        return {};
    auto parts = place_parts(at);
    auto made = json_remove(*now, at);
    while (made && emptied && parts.size() > 1) {
        parts.pop_back();
        const auto parent = place_of_parts(parts, parts.size());
        const auto left = json_at(*made, parent);
        if (!left || !left->is_object() || !left->empty())
            break;
        made = json_remove(*made, parent);
    }
    if (!made)
        return core::fail(made.error().code, file + ": " + made.error().message + ".");
    texts_[file] = std::move(*made);
    note(file, at, *old, nullptr);
    return {};
}

void data_edit::put(const std::string& file, std::string text, const std::string& at, json was,
                    json now) {
    texts_[file] = std::move(text);
    note(file, at, std::move(was), std::move(now));
}

void data_edit::spell_as_before(const std::string& file, const std::string& at,
                                const std::function<nlohmann::json(const nlohmann::json&)>& same) {
    const auto held = texts_.find(file);
    if (held == texts_.end())
        return;
    const auto now = json_at(held->second, at);
    if (!now)
        return;
    const auto wanted = same(nlohmann::json(*now));
    for (const auto& text : on_.pack.earlier_texts(file)) {
        const auto was = json_at(text, at);
        if (!was || same(nlohmann::json(*was)) != wanted)
            continue;
        const auto spelled = json_spelled_at(text, at);
        if (auto made = spelled ? json_spell(held->second, at, *spelled) : spelled) {
            if (*was != *now)
                note(file, at, *now, *was);
            held->second = std::move(*made);
        }
        return;
    }
}

std::optional<std::string> data_edit::now_at(const word_at& place) const {
    const auto now = text(place.file);
    return now ? text_at(place.file, *now, place.at) : std::nullopt;
}

bool data_edit::changed_text(const std::string& file, const std::string& words) const {
    return std::ranges::any_of(changes_, [&](const change& one) {
        return one.file == file && one.was.is_string() && one.was != one.now &&
               shortened(one.was.get<std::string>()) == words;
    });
}

core::result<void> data_edit::carry_words(const std::vector<maker>& makers) {
    const auto same = same_words_of(on_.pack);
    if (!same)
        return std::unexpected(same.error());
    if (same->empty() &&
        std::ranges::all_of(makers, [](const maker& one) { return one.words.empty(); }))
        return {};
    links_ = links_of(makers, *same, [&](const std::string& file) -> const std::string* {
        // (As the files were before the change.)
        if (!read_.contains(file) && !text(file))
            return nullptr;
        const auto found = read_.find(file);
        return found == read_.end() ? nullptr : &found->second;
    });
    struct moved {
        word_at place;
        std::string was, now;
    };
    std::vector<moved> queue;
    std::set<word_at> done;
    for (const auto& [file, now] : texts_)
        if (const auto read = read_.find(file); read != read_.end() && file.ends_with(".json"))
            for (const auto& one : differences(read->second, now))
                if (one.words) {
                    queue.push_back({{file, one.at}, one.was, one.now});
                    done.insert(queue.back().place);
                }
    for (std::size_t i = 0; i < queue.size(); ++i) {
        const auto from = queue[i];
        for (const auto& link : links_) {
            const auto* const other = link.from == from.place ? &link.to
                                      : link.to == from.place ? &link.from
                                                              : nullptr;
            if (!other || done.contains(*other))
                continue;
            // (One that says something else, or has been moved, is left.)
            if (now_at(*other) != from.was)
                continue;
            const auto held = text(other->file);
            if (!held)
                return std::unexpected(held.error());
            auto made = with_text_at(other->file, *held, other->at, from.now);
            if (!made)
                return core::fail(made.error().code,
                                  other->file + ": " + made.error().message + ".");
            texts_[other->file] = std::move(*made);
            note(other->file, other->at, from.was, from.now);
            done.insert(*other);
            queue.push_back({*other, from.was, from.now});
        }
    }
    return {};
}

std::string data_edit::but_for_copies(const std::string& file, const std::string& was) const {
    std::string out = was;
    for (const auto& link : links_) {
        if (link.tool.empty() || link.to.file != file)
            continue;
        const auto now = now_at(link.to);
        if (!now || now != now_at(link.from) || text_at(file, out, link.to.at) == now)
            continue;
        if (auto made = with_text_at(file, out, link.to.at, *now))
            out = std::move(*made);
    }
    return out;
}

std::vector<std::string> data_edit::tools_to_run(const std::vector<maker>& makers) const {
    std::vector<std::string> out;
    for (const auto& tool : makers) {
        const auto has_it = [&](const std::string& file, const difference& one) {
            bool copied = false;
            for (const auto& link : links_)
                if (one.words && link.tool == tool.run && link.from == word_at{file, one.at}) {
                    if (now_at(link.to) != one.now)
                        return false;
                    copied = true;
                }
            return copied;
        };
        const bool run = std::ranges::any_of(texts_, [&](const auto& each) {
            const auto& [file, now] = each;
            const auto read = read_.find(file);
            const auto changed =
                differences(read == read_.end() ? std::string("null") : read->second, now);
            return std::ranges::any_of(tool.reads, [&](const std::string& pattern) {
                return names_path(parts_of_place(pattern).first, file) &&
                       std::ranges::any_of(changed, [&](const difference& one) {
                           return touches(pattern, file, one.at) && !has_it(file, one);
                       });
            });
        });
        if (run && std::ranges::find(out, tool.run) == out.end())
            out.push_back(tool.run);
    }
    return out;
}

core::result<void> data_edit::bring_ledgers_up_to_date() {
    const auto sum = [](const std::string& text) {
        return core::sha256_hex(
            core::byte_view(reinterpret_cast<const std::uint8_t*>(text.data()), text.size()));
    };
    const auto changed = texts_;
    for (const auto& ledger : on_.pack.files()) {
        if (!is_ledger(ledger))
            continue;
        const auto held = text(ledger);
        if (!held)
            return std::unexpected(held.error());
        std::string made = *held;
        for (const auto& [file, now] : changed) {
            const auto read = read_.find(file);
            const auto listed = checksum_in(made, file);
            if (!listed || (read != read_.end() && read->second == now))
                continue;
            // (One that was not the file's before the change either is for a person to look at.)
            if (read == read_.end() || *listed != sum(read->second)) {
                say(ledger + " has a checksum of " + file +
                    " that was wrong before this change too, so it was left as it is. Bring it up "
                    "to date by hand.");
                continue;
            }
            made = with_checksum(std::move(made), file, sum(now));
            say("The checksum of " + file + " in " + ledger + " was brought up to date.");
        }
        if (made != *held)
            texts_[ledger] = std::move(made);
    }
    return {};
}

void data_edit::say(const std::string& sentence) {
    if (std::ranges::find(says_, sentence) == says_.end())
        says_.push_back(sentence);
}

void data_edit::say_who_gets_it(const held_game& before) {
    // (Where a system is added, a line for its page is of no use to a game that has not got it.)
    const bool adds = std::ranges::any_of(changes_, [](const change& one) {
        return one.file.starts_with("clusters/") && one.was.is_null() &&
               one.at.starts_with("systems/") && place_parts(one.at).size() == 2;
    });
    for (const auto& one : changes_) {
        const auto parts = place_parts(one.at);
        const auto starts = [&](std::string_view with) { return one.at.starts_with(with); };
        if (one.file.starts_with("clusters/") && parts.size() > 1) {
            const auto place = parts[0] + "/" + parts[1];
            const auto name = value(one.file, place + "/name");
            if (one.at == place && one.was.is_null() && name.is_string()) {
                say("Games already begun do not get " + name.get<std::string>() +
                    ". The change reaches new games only.");
                continue;
            }
            if (one.at.ends_with("/id") || (parts.size() > 2 && parts[2] == "formerly"))
                continue; // (told with the name)
            if (one.at.ends_with("/name") && one.was.is_string()) {
                say("Games already begun keep the name " + one.was.get<std::string>() +
                    ". The change reaches new games only.");
                continue;
            }
            say("Games already begun keep " +
                (name.is_string() ? name.get<std::string>() : std::string("the system")) +
                " as it was. The change reaches new games only.");
        } else if (one.at.find("/starting_record") != std::string::npos ||
                   one.file == "content/starting_goods.json" ||
                   (one.file == "rules/numbers.json" && starts("starting_pods")) ||
                   (one.file == "rules/ship.json" && starts("new_ship"))) {
            say("The change reaches new games only. Games already begun keep what they have.");
        } else if (one.file == "prices.json" && starts("species/") && parts.size() > 1) {
            say("Games already begun take the new prices too, except a game in which a "
                "conversation has changed the prices of the " +
                people_words(before, before.data().species_of(parts[1])) +
                ". That game keeps its own prices for them.");
        } else if (one.file == "prices.json" || one.file == "talk_prices.json" ||
                   one.file == "encounters.json" || one.file == "species.json" ||
                   one.file == "cues.json" || one.file.starts_with("rules/fight") ||
                   one.file == "rules/fleet_ships.json" || one.file == "rules/numbers.json" ||
                   (one.file == "rules/ship.json" &&
                    (starts("numbers") || starts("hull") || starts("hit_table") ||
                     starts("above_count") || starts("roles"))) ||
                   (one.file == "content/screen_words.json" && !adds)) {
            say("Games already begun take the change too.");
        }
    }
}

namespace {

/// What a refusal for the sake of saved games says before and after what they would lack.
constexpr const char* saves_lost_start = "games saved before it will no longer load (";
constexpr const char* saves_lost_end = ". To make it all the same, give breaks_saves=true.";

} // namespace

std::optional<std::string> saves_lost_by(const std::string& message) {
    const auto start = message.find(saves_lost_start);
    const auto end = message.rfind(std::string(")") + saves_lost_end);
    if (start == std::string::npos || end == std::string::npos)
        return std::nullopt;
    const auto from = start + std::string_view(saves_lost_start).size();
    return from <= end ? std::optional(message.substr(from, end - from)) : std::nullopt;
}

core::result<json> data_edit::finish(const std::string& command, const json& args,
                                     const held_game& before, const told& more) {
    // (A value put back to what it was is no change.)
    std::erase_if(changes_, [](const change& one) { return one.was == one.now; });
    const bool preview = args.value("preview", false);
    json out{{"changed", json::array()}, {"changes", json::array()}};
    if (preview)
        out["preview"] = true;
    if (changes_.empty()) {
        say("Nothing changed, because the pack has these values already.");
        out["says"] = says_;
        return out;
    }
    const auto refuse = [](const std::string& why) {
        return core::fail(core::errc::invalid, "The studio did not make the change, because " +
                                                   why + " Nothing was written.");
    };
    const auto makers = makers_of(on_.pack);
    if (!makers)
        return std::unexpected(makers.error());
    if (const auto ok = carry_words(*makers); !ok)
        return std::unexpected(ok.error());
    if (const auto ok = bring_ledgers_up_to_date(); !ok)
        return std::unexpected(ok.error());
    for (const auto& [file, now] : texts_) {
        // (A file the change makes held nothing.)
        const auto read = read_.find(file);
        const std::string was = read == read_.end() ? std::string() : read->second;
        // (The values the command went by are those the game had as it was read.)
        if (const auto seen = before.texts->find(file);
            seen != before.texts->end() && seen->second != was)
            return refuse(file + " was changed by something else while the command ran.");
        if (const auto why = written_by_a_tool(*makers, file, but_for_copies(file, was), now))
            return refuse("of " + file + ": " + *why + ".");
    }
    const auto after = read_held_game(on_.pack, texts_);
    if (!after)
        return refuse("the game would not read it (" + after.error().message + ").");
    for (const auto& [file, now] : texts_)
        if (is_data_file(file) && !after->asked.contains(vfs::normalise_path(file)))
            return refuse("the game does not read " + file + ", so the change would do nothing.");
    for (const auto& [file, now] : texts_)
        if (const auto read = read_.find(file); read != read_.end())
            if (const auto why = no_room_on_page(*after, file, read->second, now))
                return refuse(*why);
    // (What a person could not play is no change to make, whichever command makes it.)
    const auto troubles = new_fight_troubles(before, *after);
    for (const auto& one : troubles)
        if (one.broken)
            return refuse(one.words);
    if (const auto lacks = what_saves_lack(before, *after); !lacks.empty()) {
        std::string told_lacks;
        for (const auto& one : lacks)
            told_lacks += (told_lacks.empty() ? "" : "; ") + one;
        const std::string why = saves_lost_start + told_lacks + ")";
        if (!args.value("breaks_saves", false))
            return refuse(why + saves_lost_end +
                          " An AI agent must "
                          "ask the person whose pack it is first.");
        say("Games saved before this change no longer load.");
    } else {
        // (Those that no longer load take nothing.)
        say_who_gets_it(before);
    }
    for (const auto& one : changes_)
        if (const auto why = why_idle(before, {one.at, one.file, one.at}); !why.empty())
            say(why);
    for (const auto& one : troubles) {
        std::string words = one.words;
        words.front() = static_cast<char>(std::toupper(static_cast<unsigned char>(words.front())));
        say("Take care: " + words);
    }
    if (more)
        more(*this, *after);
    for (const auto& one : changes_)
        out["changes"].push_back(
            {{"file", one.file}, {"at", one.at}, {"was", one.was}, {"now", one.now}});
    for (const auto& [file, now] : texts_)
        out["changed"].push_back(file);
    if (const auto run = tools_to_run(*makers); !run.empty()) {
        out["run_again"] = run;
        say("Files made from what changed may now be out of date. Run the tools listed "
            "with this answer again, in the pack's folder.");
    }
    out["says"] = says_;
    if (!after->host->notices().empty())
        out["notices"] = after->host->notices();
    if (preview)
        return out;
    project::texts_before made_from(read_.begin(), read_.end());
    for (const auto& [file, now] : texts_)
        made_from.try_emplace(file, std::nullopt); // (one the change makes was not there)
    auto held = hold(on_, command, {texts_.begin(), texts_.end()}, made_from);
    if (!held)
        return std::unexpected(held.error());
    out["changed"] = held->at("changed");
    // (What the encounters' rules know of the game is read again.)
    on_.encounters.reset();
    return out;
}

} // namespace starspeed::studio
