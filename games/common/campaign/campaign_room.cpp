// The campaign's rooms: the screen of a room a script registered, with its set file read, its
// backdrop and its objects' sprites taken from the game's files.
#include "games/common/campaign/game_internal.h"
#include "games/common/campaign/talks_subsystem.h"
#include "games/common/hooks/room_scripts.h"
#include "games/common/preferences.h"
#include "games/common/room/room_screen.h"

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

} // namespace

std::string campaign::room_save_refusal() const {
    const auto no = [this] {
        const auto words = page_refusal();
        return words.empty() ? std::string("not here") : words;
    };
    if (!data().saving.declared || !data().saving.allows("room") || *rooms_open_ != 1 ||
        room_shown_->unsaved)
        return no();
    // (What the checkpoint under the room is made with, the system the ship is at, leaves out a
    // journey under way (a meeting, a warning, the drive) and what a cockpit holds: a fight, a
    // fleet near or closing, the drive's rush. A load would come back without them.)
    if (travelling().journey().active)
        return no();
    if (const auto shown = cockpits().cockpit_shown().lock())
        if (const auto* const cockpit = *shown;
            cockpit && (cockpit->may_fight() || cockpit->driving() || cockpit->coming_in()))
            return no();
    return {};
}

const hooks::room_scripts* campaign::room_scripts() const {
    return services_ && services_->has<hooks::room_scripts>()
               ? &*ext::service_ref<hooks::room_scripts>(*services_)
               : nullptr;
}

std::unique_ptr<ui::screen> campaign::make_room(std::string_view name, const std::string& arguments,
                                                std::string& why, const room_entering& how) {
    if (!services_ || !services_->has<hooks::room_scripts>()) {
        why = "this program runs no scripts, and so no rooms";
        return nullptr;
    }
    auto script = ext::service_ref<hooks::room_scripts>(*services_)->play(name, arguments, why);
    if (!script)
        return nullptr;
    const std::string room_name(name);
    // The set file, where the room has one.
    room::room_set set;
    if (const auto& named = script->options().set) {
        const std::string path = room::set_path(*named);
        const auto bytes = files().read(path);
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
        a.backdrop = content_->picture(set.backdrop);
        if (!a.backdrop) {
            why = room::set_path(script->options().set.value_or(room_name)) +
                  ": 'backdrop': the game has no picture pictures/" + set.backdrop + ".png";
            return nullptr;
        }
    }
    a.colour = set.colour;
    // (Its space: the set's, or else its backdrop's size, or else the original games'.)
    room::room_setup setup;
    if (set.space_given)
        setup.space = set.space;
    else if (a.backdrop)
        setup.space = {a.backdrop->width, a.backdrop->height, set.space.shape};
    std::int64_t entered = 0;
    if (auto* const vars = mod_variables())
        if (const auto at = vars->find("room." + room_name + ".entered"); at != vars->end())
            entered = at->second;
    setup.seed = room_seed(script->options().seed, set.seed, entered);
    // (Each sprite read once a room, however many of its objects show it.)
    setup.sprite =
        [this, read = std::make_shared<std::map<
                   std::string, core::result<std::shared_ptr<const animation::sprite_sheet>>>>()](
            const std::string& sprite)
        -> core::result<std::shared_ptr<const animation::sprite_sheet>> {
        if (const auto at = read->find(sprite); at != read->end())
            return at->second;
        return read->emplace(sprite, content_->sprite(sprite)).first->second;
    };
    setup.cue_loops = [this](std::string_view cue) { return cue_loops(data().cues, cue); };
    // The words' and the strip's boxes: the pack's, each font they name one of the game's.
    if (const auto* boxes = content_->boxes())
        setup.boxes = *boxes;
    const auto font_of =
        [this, read = std::make_shared<
                   std::map<std::string, std::shared_ptr<const content::font>, std::less<>>>()](
            std::string_view font) -> std::shared_ptr<const content::font> {
        if (const auto at = read->find(font); at != read->end())
            return at->second;
        std::shared_ptr<const content::font> found;
        if (auto fonts = content_->fonts(font); fonts && !fonts->empty())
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
    a.go = [this, unsaved = how.unsaved](const room::going_on& next, int chain,
                                         std::string& why_not) {
        return make_room(next.room, next.args, why_not, {next.entry, chain, nullptr, unsaved});
    };
    a.script = std::move(script);
    const bool in_game = mod_variables() != nullptr;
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
        std::shared_ptr<room_shown> now;
        room::director* room;
        ~shown() {
            if (now->room == room)
                *now = {};
        }
    };
    auto showing = std::make_shared<shown>(shown{room_shown_, a.room.get()});
    a.entered = [this, room_name, in_game, restored, showing, unsaved = how.unsaved,
                 alive = std::make_shared<counted>(rooms_open_)] {
        *showing->now = {showing->room, room_name, unsaved};
        // (Counted as it is entered, and kept with the game: the next entry seeds its own numbers.
        // A room a saved game is loaded in was counted as it was first entered.)
        if (in_game && !restored)
            if (auto* const vars = mod_variables())
                ++(*vars)["room." + room_name + ".entered"];
        publish(hooks::room_entered{room_name});
    };
    a.clicked = [this, room_name](const std::string& object) {
        publish(hooks::room_clicked{room_name, object});
    };
    a.left = [this, room_name] { publish(hooks::room_left{room_name}); };
    a.chose = [this, room_name](const std::string& choice, int answer) {
        publish(hooks::room_choice{room_name, choice, answer});
    };
    a.font = font_of;
    a.talk = [this](int species, std::shared_ptr<screens::talk_presenter> presenter,
                    std::string& why) {
        return make_room_talk(species, std::move(presenter), why);
    };
    a.talks_as_menus = [kept = preferences_] {
        return kept && kept->values().video.talks_as_menus;
    };
    a.trade = [this](int species, std::string& why_not) -> std::unique_ptr<ui::screen> {
        // (As a talk's `trade` action opens it: the species' prices, the page over the room.)
        if (!mod_variables()) {
            why_not = "no game is being played";
            return nullptr;
        }
        if (!has_subsystem(subsystem_names::trade)) {
            why_not = "the game has no trade";
            return nullptr;
        }
        auto page = make_trade(species);
        if (!page)
            why_not = "the species " + std::to_string(species) +
                      " has no prices to trade at (prices.json)";
        return page;
    };
    a.deals = [this] { return deals_made_; };
    // (The save and load keys, in a game that says where it may be saved: a save from the room
    // resumes in it, over the checkpoint the game names it inside.)
    if (data().saving.declared)
        a.files =
            [this](bool saving, const nlohmann::json& kept,
                   std::shared_ptr<std::unique_ptr<ui::screen>> sink,
                   std::string& refusal) -> std::unique_ptr<ui::screen> {
            if (saving) {
                refusal = room_save_refusal();
                if (refusal.empty() && !mod_variables())
                    refusal = page_refusal();
                if (!refusal.empty())
                    return nullptr;
                hooks::screen_args at;
                at.system = ship_system();
                save_site_ = resume_point{"room", std::move(at), kept};
            }
            auto dialog = file_dialog_page(saving, std::move(sink));
            save_site_.reset();
            return dialog;
        };
    a.answers = room_answers_;
    a.done = room_done_;
    return std::make_unique<room::screen>(std::move(a));
}

} // namespace starspeed::games::common

namespace starspeed::games::common {

std::unique_ptr<ui::screen>
campaign::make_room_talk(int species, std::shared_ptr<screens::talk_presenter> presenter,
                         std::string& why) {
    // (As a script's talk.open has it: the talk with the species at the system the ship is at.)
    if (!mod_variables()) {
        why = "no game is being played";
        return nullptr;
    }
    const entt::entity here = ship_system();
    if (here == entt::null) {
        why = "the ship is at no system";
        return nullptr;
    }
    if (!has_talk_with(species)) {
        why = "the game has no talk with species " + std::to_string(species) + " in this cluster";
        return nullptr;
    }
    if (*talks_part().talks_open > 0) {
        why = "a talk is open already (the room was entered from it): a room opens no talk over "
              "another";
        return nullptr;
    }
    auto made =
        make_conversation(species, world_.get<star_system_info>(here).kind == 2 ? 2 : 1, false);
    auto* const talk = dynamic_cast<screens::conversation_screen*>(made.get());
    if (!talk) {
        why = "no one answers";
        return nullptr;
    }
    // (No saving from a talk in a room, as from the room; shown in the room, it leaves the
    // room's tune as it is.)
    talk->set_file_dialog({}, {});
    if (presenter) {
        talk->set_presenter(std::move(presenter));
        talk->set_tunes(0, 0);
    }
    return made;
}

} // namespace starspeed::games::common
