// The campaign's rooms: the screen of a room a script registered, with its set file read, its
// backdrop and its objects' sprites taken from the game's files.
#include "games/common/campaign/game_internal.h"
#include "games/common/campaign/talks_subsystem.h"
#include "games/common/hooks/room_scripts.h"
#include "games/common/preferences.h"
#include "games/common/screens/pilot_screen.h"
#include "games/wide/campaign/wide_campaign.h"
#include "games/wide/room/room_director.h"
#include "games/wide/room/room_screen.h"

#include <map>
#include <string>
#include <utility>
#include <variant>

namespace starspeed::games::common {

namespace {

/// Whether a source of the cue plays until it is stopped.
bool cue_loops(const audio::cue_map& cues, std::string_view name) {
    const auto* cue = cues.find(name);
    if (!cue)
        return false;
    for (const auto& source : cue->sources)
        if (std::visit(
                [](const auto& s) {
                    if constexpr (requires { s.loop; })
                        return s.loop;
                    else
                        return false;
                },
                source))
            return true;
    return false;
}

/// The room's own seed: its script's, its set's and how many times it has been entered, mixed in
/// whole numbers (so that each entry plays its own numbers, the same in a replay).
std::uint32_t room_seed(std::int64_t script, std::int64_t set, std::int64_t entered) {
    std::uint64_t mixed = static_cast<std::uint64_t>(script) * 0x9E3779B97F4A7C15ULL;
    mixed ^= static_cast<std::uint64_t>(set) + 0x632BE59BD9B4E019ULL + (mixed << 6) + (mixed >> 2);
    mixed ^= static_cast<std::uint64_t>(entered) * 0xD6E8FEB86659FD93ULL;
    mixed ^= mixed >> 29;
    return static_cast<std::uint32_t>(mixed ^ (mixed >> 32));
}

/// The depth of `value`'s arrays and objects inside each other, counted to `most` + 1 at most.
int depth_of(const nlohmann::json& value, int most) {
    if (!value.is_structured())
        return 0;
    if (most < 0)
        return 1;
    int deepest = 0;
    for (const auto& item : value)
        deepest = std::max(deepest, depth_of(item, most - 1));
    return deepest + 1;
}

/// What the pilot of `chosen` wears in a room: every suit in the colours the game holds for it.
room::pilot_worn worn_by(const screens::pilot_page& page, const screens::pilot_choice& chosen) {
    room::pilot_worn out;
    for (std::size_t i = 0; i < page.suits.size(); ++i) {
        const auto& suit = page.suits[i];
        if (i == chosen.suit || !out.dyes.contains(suit.costume))
            out.dyes[suit.costume] =
                screens::pilot_table(suit, i == chosen.suit ? chosen.scheme : 0);
    }
    out.costume = page.suits[chosen.suit].costume;
    return out;
}

} // namespace

core::result<saved_room> read_saved_room(const nlohmann::json& in) {
    const auto bad = [](const std::string& why) -> core::result<saved_room> {
        return core::fail(core::errc::invalid, why);
    };
    if (!in.is_object())
        return bad("it must be an object of \"name\", \"args\" and \"state\"");
    // (Its depth first: what is too deep is not written out to be measured.)
    if (depth_of(in, room::ceilings::saved_depth + 2) > room::ceilings::saved_depth + 2)
        return bad("its tables go more than " + std::to_string(room::ceilings::saved_depth) +
                   " deep (a technical ceiling)");
    if (in.dump().size() > room::ceilings::saved_bytes)
        return bad("it comes to more than " + std::to_string(room::ceilings::saved_bytes >> 20) +
                   " MiB (a technical ceiling of a room in a saved game)");
    for (const auto& [key, value] : in.items())
        if (key != "name" && key != "args" && key != "state")
            return bad("there is nothing called '" + key.substr(0, 32) + "'");
    saved_room out;
    const auto name = in.find("name");
    if (name == in.end() || !name->is_string() || !room::room_name(name->get<std::string>()))
        return bad("\"name\" must be the name of a room");
    out.name = name->get<std::string>();
    if (const auto args = in.find("args"); args != in.end()) {
        if (!args->is_object() && !args->is_array())
            return bad("\"args\" must be a table of plain values");
        if (depth_of(*args, room::ceilings::saved_depth) > room::ceilings::saved_depth)
            return bad("\"args\": its tables go more than " +
                       std::to_string(room::ceilings::saved_depth) + " deep (a technical ceiling)");
        out.args = args->dump();
    }
    const auto state = in.find("state");
    if (state == in.end())
        return bad("\"state\" is needed");
    auto kept = room::kept_from_json(*state);
    if (!kept)
        return bad("\"state\": " + kept.error().message);
    out.state = std::make_shared<const room::kept_room>(std::move(*kept));
    return out;
}

std::unique_ptr<ui::screen> wide_campaign_scenes::room_screen_of(campaign& game,
                                                                 std::string_view name,
                                                                 const std::string& arguments,
                                                                 std::string& why,
                                                                 const room_entering& how) {
    campaign* const self = &game;
    auto script =
        ext::service_ref<hooks::room_scripts>(*self->services_)->play(name, arguments, why);
    if (!script)
        return nullptr;
    const std::string room_name(name);
    // The set file, where the room has one.
    room::room_set set;
    if (const auto& named = script->options().set) {
        const std::string path = room::set_path(*named);
        const auto bytes = self->files().read(path);
        if (!bytes) {
            why = "the room '" + room_name + "' has no set file " + path +
                  " (a room without one says set = false)";
            return nullptr;
        }
        auto read = room::read_set(
            std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size()), path);
        if (!read) {
            why = read.error().message;
            return nullptr;
        }
        set = std::move(*read);
    }
    room::screen::assets a;
    if (!set.backdrop.empty()) {
        // (Another picture may stand in for it: content/stand_ins.json.)
        const auto shown = self->stood_in(self->content_->stood_in().pictures, set.backdrop);
        a.backdrop = self->content_->picture(shown);
        if (!a.backdrop) {
            why = room::set_path(script->options().set.value_or(room_name)) +
                  ": 'backdrop': the game has no picture pictures/" + shown + ".png";
            return nullptr;
        }
    }
    a.colour = set.colour;
    a.outline = set.outline;
    // (Its space: the set's, or else its backdrop's size, or else the original games'.)
    room::room_setup setup;
    if (set.space_given)
        setup.space = set.space;
    else if (a.backdrop)
        setup.space = {a.backdrop->width, a.backdrop->height, set.space.shape};
    std::int64_t entered = 0;
    if (auto* const vars = self->mod_variables())
        if (const auto at = vars->find("room." + room_name + ".entered"); at != vars->end())
            entered = at->second;
    setup.seed = room_seed(script->options().seed, set.seed, entered);
    // (Each sprite read once a room, however many of its objects show it.)
    setup.sprite =
        [self, read = std::make_shared<std::map<
                   std::string, core::result<std::shared_ptr<const animation::sprite_sheet>>>>()](
            const std::string& sprite)
        -> core::result<std::shared_ptr<const animation::sprite_sheet>> {
        if (const auto at = read->find(sprite); at != read->end())
            return at->second;
        return read->emplace(sprite, self->content_->sprite(sprite)).first->second;
    };
    // (The pilot's suits, each in the colours the game holds for it, and which one is worn.)
    if (const auto page = self->content_->pilot()) {
        screens::pilot_choice chosen;
        for (const auto [e, kept] : self->world().view<const variables, player_tag>().each())
            chosen = screens::pilot_chosen(*page, kept.values, kept.texts);
        auto worn = worn_by(*page, chosen);
        setup.pilot_costume = std::move(worn.costume);
        setup.dyes = std::move(worn.dyes);
    }
    setup.cue_loops = [self](std::string_view cue) { return cue_loops(self->data().cues, cue); };
    // The words' and the strip's boxes: the pack's, each font they name one of the game's.
    if (const auto* boxes = self->content_->boxes())
        setup.boxes = *boxes;
    const auto font_of =
        [self, read = std::make_shared<
                   std::map<std::string, std::shared_ptr<const content::font>, std::less<>>>()](
            std::string_view font) -> std::shared_ptr<const content::font> {
        if (const auto at = read->find(font); at != read->end())
            return at->second;
        std::shared_ptr<const content::font> found;
        if (auto fonts = self->content_->fonts(font); fonts && !fonts->empty())
            found = std::make_shared<const content::font>(std::move(fonts->front()));
        read->emplace(std::string(font), found);
        return found;
    };
    setup.has_font = [font_of](std::string_view font) { return font_of(font) != nullptr; };
    auto director = std::make_unique<room::director>(std::move(setup));
    if (auto taken = director->take_set(set); !taken) {
        why = room::set_path(script->options().set.value_or(room_name)) + ": " +
              taken.error().message;
        return nullptr;
    }
    // (Loaded, it stands as the saved game kept it; else entered by an entry, where one is named.)
    if (how.kept) {
        director->restore(*how.kept);
    } else if (!how.entry.empty()) {
        if (auto entered = director->enter_by(set, how.entry); !entered) {
            why = room::set_path(script->options().set.value_or(room_name)) + ": " +
                  entered.error().message;
            return nullptr;
        }
    }
    const bool restored = how.kept != nullptr;
    a.room = std::move(director);
    a.arguments = arguments;
    a.chain = how.chain;
    a.go = [self, unsaved = how.unsaved, over = how.over](const room::going_on& next, int chain,
                                         std::string& why_not) {
        return self->make_room(next.room, next.args, why_not,
                               {next.entry, chain, nullptr, unsaved, over});
    };
    a.script = std::move(script);
    const bool in_game = self->mod_variables() != nullptr;
    // (Counted while its screen lives.)
    struct counted {
        std::shared_ptr<int> open;
        explicit counted(std::shared_ptr<int> o) : open(std::move(o)) { ++*open; }
        ~counted() { --*open; }
        counted(const counted&) = delete;
        counted& operator=(const counted&) = delete;
    };
    // (The room shown, for a talk's `room_state:`, until its screen goes.)
    struct shown {
        std::shared_ptr<campaign::room_shown> now;
        room::director* room;
        ~shown() {
            if (now->room == room)
                *now = {};
        }
    };
    auto showing = std::make_shared<shown>(shown{self->room_shown_, a.room.get()});
    a.entered = [self, room_name, in_game, restored, showing, unsaved = how.unsaved,
                 alive = std::make_shared<counted>(self->rooms_open_)] {
        *showing->now = {showing->room, room_name, unsaved};
        // (Counted as it is entered, and kept with the game: the next entry seeds its own numbers.
        // A room a saved game is loaded in was counted as it was first entered.)
        if (in_game && !restored)
            if (auto* const vars = self->mod_variables())
                ++(*vars)["room." + room_name + ".entered"];
        self->publish(hooks::room_entered{room_name});
    };
    a.clicked = [self, room_name](const std::string& object) {
        self->publish(hooks::room_clicked{room_name, object});
    };
    a.left = [self, room_name] { self->publish(hooks::room_left{room_name}); };
    a.chose = [self, room_name](const std::string& choice, int answer) {
        self->publish(hooks::room_choice{room_name, choice, answer});
    };
    a.font = font_of;
    a.talk = [self](int species, std::shared_ptr<screens::talk_presenter> presenter,
                    std::string& why) {
        return self->make_room_talk(species, std::move(presenter), why);
    };
    a.talks_as_menus = [kept = self->preferences_] {
        return kept && kept->values().video.talks_as_menus;
    };
    a.trade = [self](int species, std::string& why_not) -> std::unique_ptr<ui::screen> {
        // (As a talk's `trade` action opens it: the species' prices, the page over the room.)
        if (!self->mod_variables()) {
            why_not = "no game is being played";
            return nullptr;
        }
        if (!self->has_subsystem(subsystem_names::trade)) {
            why_not = "the game has no trade";
            return nullptr;
        }
        auto page = self->make_trade(species);
        if (!page)
            why_not = "the species " + std::to_string(species) +
                      " has no prices to trade at (prices.json)";
        return page;
    };
    a.looks = [self](std::shared_ptr<std::optional<room::pilot_worn>> kept,
                     std::string& why_not) -> std::unique_ptr<ui::screen> {
        const auto page = self->content_->pilot();
        if (!page) {
            why_not = "the game has no pilot to change the looks of (pilot.json)";
            return nullptr;
        }
        const auto view = self->world().view<variables, player_tag>();
        if (view.begin() == view.end()) {
            why_not = "no game is being played";
            return nullptr;
        }
        const auto& now = view.get<variables>(*view.begin());
        auto held = screens::pilot_chosen(*page, now.values, now.texts);
        held.name = screens::pilot_name_held(now.values, now.texts,
                                             page->names.empty() ? "Pilot" : page->names.front());
        return std::make_unique<screens::pilot_screen>(
            page, std::move(held),
            [self, page, kept](const screens::pilot_choice& chosen) -> std::unique_ptr<ui::screen> {
                for (const auto [e, vars] : self->world().view<variables, player_tag>().each())
                    screens::keep_pilot_looks(*page, chosen, vars.values, vars.texts);
                *kept = worn_by(*page, chosen);
                return nullptr;
            });
    };
    a.deals = [self] { return self->deals_made_; };
    // (The save and load keys, in a game that says where it may be saved: a save from the room
    // resumes in it, over the checkpoint the game names it inside.)
    if (self->data().saving.declared)
        a.files = [self, over = how.over](bool saving, const nlohmann::json& kept,
                         std::shared_ptr<std::unique_ptr<ui::screen>> sink,
                         std::string& refusal) -> std::unique_ptr<ui::screen> {
            if (saving) {
                refusal = self->room_save_refusal();
                if (refusal.empty() && !self->mod_variables())
                    refusal = self->page_refusal();
                if (!refusal.empty())
                    return nullptr;
                // (Over a cockpit, the ship is saved as that has it now, as a save there does.)
                if (const auto shown = self->cockpits().cockpit_shown().lock(); shown && *shown)
                    self->take_ship_of(**shown);
                hooks::screen_args at;
                at.system = self->ship_system();
                // (Member by member: MSVC does not take the braced form here.)
                campaign::resume_point site;
                site.screen = "room";
                site.args = std::move(at);
                site.room = kept;
                site.room_over = over;
                self->save_site_ = std::move(site);
            }
            auto dialog = self->file_dialog_page(saving, std::move(sink));
            self->save_site_.reset();
            return dialog;
        };
    a.answers = self->room_answers_;
    a.done = self->room_done_;
    return std::make_unique<room::screen>(std::move(a));
}

} // namespace starspeed::games::common
