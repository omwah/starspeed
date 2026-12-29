// The campaign's side of the calls a script offers: one is kept in the saved game's variables until
// it is answered or rings out, ticked by the cockpit that could be rung. Also the lines scripts
// leave for the cockpit's console.
#include "core/words.h"
#include "games/common/campaign/game_internal.h"
#include "games/common/campaign/talks_subsystem.h"
#include "games/common/screens/live_call.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::games::common {

namespace {

// (All in ticks but the species, the system (its place in the cluster from 1; 0: any) and the
// tries. `again` below nought: at the next arrival.)
constexpr const char* offered = "call.species";
constexpr const char* offered_story = "call.story";
constexpr const char* offered_system = "call.system";
constexpr const char* ring_left = "call.left";
constexpr const char* ring_length = "call.ring";
constexpr const char* again_after = "call.again";
constexpr const char* wait_left = "call.wait";
constexpr const char* rung_out = "call.tries";
constexpr const char* notices = "call.notices";

constexpr std::size_t most_notices = 8;

void clear_offer(hooks::variable_map& vars) {
    for (const auto* const name : {offered, offered_story, offered_system, ring_left, ring_length,
                                   again_after, wait_left, rung_out})
        vars.erase(name);
}

std::int64_t read(const hooks::variable_map& vars, const char* name) {
    const auto found = vars.find(name);
    return found == vars.end() ? 0 : found->second;
}

} // namespace

bool campaign::offer_call(int species, const call_offer& how, std::string& why) {
    auto* const vars = mod_variables();
    if (!vars) {
        why = core::tr("campaign_calls.no_call_can_offered_no");
        return false;
    }
    if (!holds_live_calls()) {
        why = core::tr("campaign_calls.game_holds_no_calls_over");
        return false;
    }
    if (!has_talk_with(species) ||
        talks_part().talk_scenes.count(current_cluster_ * 100 + species) == 0) {
        why =
            core::tr("campaign_calls.species_has_no_conversation_scene", {std::to_string(species)});
        return false;
    }
    if (read(*vars, offered) != 0) {
        why = core::tr("campaign_calls.call_offered_already_one_rings");
        return false;
    }
    (*vars)[offered] = species;
    (*vars)[offered_story] = how.story ? 1 : 0;
    (*vars)[offered_system] = how.system < 0 ? 0 : how.system + 1;
    (*vars)[ring_length] = how.ring_ticks;
    (*vars)[ring_left] = how.ring_ticks;
    (*vars)[again_after] = how.again_ticks;
    return true;
}

std::optional<int> campaign::offered_call() {
    const auto* const vars = mod_variables();
    const auto species = vars ? read(*vars, offered) : 0;
    return species == 0 ? std::nullopt : std::optional<int>(static_cast<int>(species));
}

void campaign::cancel_call() {
    if (auto* const vars = mod_variables())
        clear_offer(*vars);
}

void campaign::call_answered(int species) {
    if (offered_call() == species)
        cancel_call();
}

void campaign::call_arrived() {
    if (auto* const vars = mod_variables(); vars && read(*vars, wait_left) < 0)
        (*vars)[wait_left] = 0;
}

std::optional<screens::combat_screen::assets::ringing> campaign::ring_call(entt::entity system,
                                                                           bool fight) {
    auto* const vars = mod_variables();
    if (!vars || read(*vars, offered) == 0 || !holds_live_calls())
        return std::nullopt;
    const int species = static_cast<int>(read(*vars, offered));
    const bool story = read(*vars, offered_story) != 0;
    // (In a fight only a story call rings; the others wait for its end.)
    if (fight && !story)
        return std::nullopt;
    if (const auto at = read(*vars, offered_system);
        at != 0 && (!world_.valid(system) || system_number(system) != at - 1))
        return std::nullopt;
    if (const auto wait = read(*vars, wait_left); wait != 0) {
        if (wait > 0)
            (*vars)[wait_left] = wait - 1;
        return std::nullopt;
    }
    auto left = read(*vars, ring_left);
    if (left <= 0) {
        // Rung out: a story call rings once more after a while, then at each arrival.
        publish(hooks::call_missed{species, story});
        if (!story) {
            clear_offer(*vars);
            return std::nullopt;
        }
        const auto tries = read(*vars, rung_out) + 1;
        const auto again = read(*vars, again_after);
        (*vars)[rung_out] = tries;
        (*vars)[wait_left] = tries == 1 && again > 0 ? again : -1;
        (*vars)[ring_left] = read(*vars, ring_length);
        return std::nullopt;
    }
    (*vars)[ring_left] = left - 1;
    const auto& look = *talks_part().talk_layout->call;
    const auto name = screens::species_name(strings_, species);
    const auto named = [&name](std::string words) {
        if (const auto at = words.find("%s"); at != std::string::npos)
            words.replace(at, 2, name);
        return words;
    };
    return screens::combat_screen::assets::ringing{
        name, named(look.ringing_words), named(look.ringing_light), look.ring_every_ticks};
}

void campaign::run_timers() {
    auto* const vars = mod_variables();
    if (!vars)
        return;
    std::vector<std::string> ended;
    for (auto at = vars->lower_bound(hooks::timer_prefix);
         at != vars->end() && at->first.starts_with(hooks::timer_prefix);)
        if (at->second <= 1) { // (a damaged saved game may hold any number)
            ended.push_back(at->first.substr(hooks::timer_prefix.size()));
            at = vars->erase(at);
        } else {
            --at->second;
            ++at;
        }
    // (Told once all have run: a handler may start one of the same name, or stop another.)
    for (const auto& one : ended)
        if (const auto dot = one.find('.'); dot != std::string::npos)
            publish(hooks::timer_ended{one.substr(0, dot), one.substr(dot + 1)});
}

bool campaign::say_notice_now(std::string_view line) {
    const auto shown = cockpits().cockpit_shown().lock();
    if (!shown || !*shown)
        return false;
    std::string words(line);
    std::ranges::replace(words, '\n', ' ');
    return (*shown)->say_now(std::move(words));
}

bool campaign::leave_notice(std::string_view line) {
    const auto shown = cockpits().cockpit_shown().lock();
    if (practising_ || (shown && *shown && (*shown)->practice())) {
        if (practice_notices_.size() >= most_notices)
            return false;
        practice_notices_.emplace_back(line);
        std::ranges::replace(practice_notices_.back(), '\n', ' ');
        return true;
    }
    auto* const texts = mod_texts();
    if (!texts)
        return false;
    auto& held = (*texts)[notices];
    if (static_cast<std::size_t>(std::ranges::count(held, '\n')) >= most_notices)
        return false;
    for (const char c : line)
        held += c == '\n' ? ' ' : c;
    held += '\n';
    return true;
}

std::string campaign::take_notice() {
    auto* const texts = mod_texts();
    if (!texts)
        return {};
    const auto found = texts->find(notices);
    if (found == texts->end())
        return {};
    const auto end = found->second.find('\n');
    auto line = found->second.substr(0, end);
    if (end == std::string::npos || end + 1 >= found->second.size())
        texts->erase(found);
    else
        found->second.erase(0, end + 1);
    return line;
}

} // namespace starspeed::games::common
